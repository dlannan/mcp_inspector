#include "sokol_gfx.h"
#include "sokol_app.h"
#include "sokol_time.h"

#define NK_INCLUDE_FIXED_TYPES
#define NK_INCLUDE_STANDARD_IO
#define NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_VERTEX_BUFFER_OUTPUT
#define NK_INCLUDE_FONT_BAKING
#define NK_INCLUDE_DEFAULT_FONT
#define NK_INCLUDE_STANDARD_VARARGS

#include "nuklear.h"
#include "sokol_nuklear.h"

#include "ui.h"
#include "json.h"

#include <stdio.h>
#include <string.h>
#include "mcp_library.h"

// TODO: Cleanup below
enum Panel
{
    PANEL_RESOURCES,
    PANEL_PROMPTS,
    PANEL_TOOLS,
    PANEL_NETWORK,
    PANEL_SAMPLING,
    PANEL_ROOTS,
    PANEL_COUNT
};

const char* panel_names[PANEL_COUNT] = 
{
    "Resources", 
    "Prompts", 
    "Tools", 
    "Network", 
    "Sampling", 
    "Roots"
};

const char * mcp_event_type_names[7] = 
{
    "MCP_EVENT_NONE",
    "MCP_EVENT_CONNECTED",
    "MCP_EVENT_DISCONNECTED",
    "MCP_EVENT_ERROR",
    "MCP_EVENT_RESPONSE",
    "MCP_EVENT_NOTIFICATION",
    "MCP_EVENT_SERVER_REQUEST"
};

int active_panel                    = PANEL_TOOLS;
bool connected                      = false;
int transport                       = 0;
char endpoint[256]                  = "http://localhost:3001/sse";
char command[256]                   = "";

// 10 buffers of 512 byte for maximum 10 properties per tool (may change).
char arguments[10][512];

int theme                           = 0;

mcp_client* mcp                     = NULL;

// TODO: These buffers need to be variable (wont know how big they can get)
#define MAX_TOOL_BUFFER 102400

char tools_json[MAX_TOOL_BUFFER]     = "";
char tool_cmd_result[MAX_TOOL_BUFFER]= "";
struct json_value *tools_obj        = NULL;
struct json_value *tools_cmd        = NULL;
struct json_value *tool_selected    = NULL;

// A json array of all the events - will clear intermittently and write to disk
struct json_value *event_history    = NULL;
const int MAX_EVENT_HISTORY         = 2000;

// Error connection string data
char connection_error[512]          = "";
struct json_value *error_history    = NULL;

uint64_t tools_request_id           = 0;

double TOOLTIP_TIME                 = 0.5;
int mousex  = 0;
int mousey  = 0;
int last_mousex  = 0;
int last_mousey  = 0;

void request_tools(void)
{
    if (!mcp || !connected)
        return;

    tools_json[0] = '\0';
    tool_selected = NULL;

    if (mcp_lib_request(mcp, "tools/list", "{}",  &tools_request_id) != 0)
    {
        snprintf(connection_error, sizeof(connection_error), "Unable to request tools");
    }
}

void request_tool_cmd(const char *params)
{
    if (!mcp || !connected)
        return;

    tools_json[0] = '\0';
    tool_cmd_result[0] = '\0';
    // printf("Params: %s\n", params);

    if (mcp_lib_request(mcp, "tools/call", params,  &tools_request_id) != 0)
    {
        snprintf(connection_error, sizeof(connection_error), "Unable to request tools");
    }
}

void ui_event(const struct sapp_event *event)
{
    switch (event->type) {
        case SAPP_EVENTTYPE_MOUSE_MOVE:
            last_mousex = mousex;
            last_mousey = mousey;
            mousex = event->mouse_dx;
            mousey = event->mouse_dy;
            break;
        default:
            break;
    }    
}

static uint64_t last_time = 0;

void add_tooltip( struct nk_context* ctx, const char *tip)
{
    uint64_t tm = stm_now();
    if(mousex != last_mousex || mousey != last_mousey) {
        last_time = tm;
        return;
    }
    double secs = stm_sec(tm - last_time);
    if(secs > TOOLTIP_TIME) {
        nk_tooltip(ctx, tip);
    }
}

void process_mcp_events(void)
{
    if (!mcp)
        return;

    mcp_event event = {0};

    while (mcp_lib_poll_event(mcp, &event) == 1)
    {
        switch (event.type)
        {
            case MCP_EVENT_CONNECTED:
                connected = true;
                connection_error[0] = '\0';
                request_tools();
                break;

            case MCP_EVENT_DISCONNECTED:
                connected = false;
                tools_json[0] = '\0';
                break;

            case MCP_EVENT_RESPONSE:
                // Collate all events in our history buffer (as json objects)
                struct json_value * event_json = NULL;
                if(event.data) {
                    event_json = json_decode(event.data);
                    char event_info[255]; 
                    sprintf(event_info, "Event: %d | %s | %s", (int)event.request_id, event.method, mcp_event_type_names[event.type]);
                    json_object_set(event_json, "event_info", json_string_new(event_info));
                    json_array_push(event_history, event_json);
                }

                if(event.method && event.data) 
                {
                    if (strcmp(event.method, "tools/list") == 0)
                    {
                        snprintf(tools_json, sizeof(tools_json), "%s", event.data);
                        tools_obj = json_decode(tools_json);
                    }
                    else if (strcmp(event.method, "tools/call") == 0)
                    {
                        size_t tsize = sizeof(tools_json);
                        if(tsize > MAX_TOOL_BUFFER) tsize = MAX_TOOL_BUFFER-1;
                        snprintf(tools_json, tsize, "%s", event.data);
                        tools_cmd = json_decode(tools_json);
                        snprintf(tool_cmd_result, tsize, "%s", tools_json);
                    }
                }
                break;

            case MCP_EVENT_ERROR:
                if (event.message)
                {
                    snprintf(connection_error, sizeof(connection_error),"%s", event.message);
                    if(event_json) json_array_push(error_history, event_json);
                }
                break;

            default:
                break;
        }

        mcp_lib_event_free(&event);
    }

    connected = mcp_lib_get_state(mcp) == MCP_STATE_CONNECTED;
}

struct nk_color rgb(int r, int g, int b)
{
    return nk_rgba(r, g, b, 255);
}

void set_style(void)
{
    struct nk_context* ctx = snk_new_frame();
    struct nk_color table[NK_COLOR_COUNT];

    table[NK_COLOR_TEXT] = rgb(220, 226, 236);
    table[NK_COLOR_WINDOW] = rgb(5, 11, 25);
    table[NK_COLOR_HEADER] = rgb(20, 29, 45);
    table[NK_COLOR_BORDER] = rgb(34, 45, 64);
    table[NK_COLOR_BUTTON] = rgb(30, 41, 59);
    table[NK_COLOR_BUTTON_HOVER] = rgb(49, 65, 89);
    table[NK_COLOR_BUTTON_ACTIVE] = rgb(59, 79, 108);
    table[NK_COLOR_TOGGLE] = rgb(22, 32, 49);
    table[NK_COLOR_TOGGLE_HOVER] = rgb(40, 55, 78);
    table[NK_COLOR_TOGGLE_CURSOR] = rgb(90, 155, 220);
    table[NK_COLOR_SELECT] = rgb(30, 48, 75);
    table[NK_COLOR_SELECT_ACTIVE] = rgb(48, 75, 112);
    table[NK_COLOR_SLIDER] = rgb(22, 32, 49);
    table[NK_COLOR_SLIDER_CURSOR] = rgb(90, 155, 220);
    table[NK_COLOR_SLIDER_CURSOR_HOVER] = rgb(115, 180, 240);
    table[NK_COLOR_SLIDER_CURSOR_ACTIVE] = rgb(130, 195, 255);
    table[NK_COLOR_PROPERTY] = rgb(15, 23, 40);
    table[NK_COLOR_EDIT] = rgb(15, 23, 40);
    table[NK_COLOR_EDIT_CURSOR] = rgb(220, 226, 236);
    table[NK_COLOR_COMBO] = rgb(15, 23, 40);
    table[NK_COLOR_CHART] = rgb(15, 23, 40);
    table[NK_COLOR_CHART_COLOR] = rgb(90, 155, 220);
    table[NK_COLOR_CHART_COLOR_HIGHLIGHT] = rgb(130, 195, 255);
    table[NK_COLOR_SCROLLBAR] = rgb(12, 19, 33);
    table[NK_COLOR_SCROLLBAR_CURSOR] = rgb(49, 65, 89);
    table[NK_COLOR_SCROLLBAR_CURSOR_HOVER] = rgb(70, 91, 122);
    table[NK_COLOR_SCROLLBAR_CURSOR_ACTIVE] = rgb(90, 115, 150);
    table[NK_COLOR_TAB_HEADER] = rgb(15, 23, 40);

    if (ctx) {
        nk_style_from_table(ctx, table);
    }
}

void draw_sidebar(struct nk_context* ctx, float height)
{
    if (nk_begin(ctx, "sidebar", nk_rect(0, 0, 210, height),
        NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_BACKGROUND))
    {
        nk_layout_row_dynamic(ctx, 1, 1);
        nk_spacing(ctx, 1);

        nk_layout_row_dynamic(ctx, 18, 1);
        nk_label(ctx, "Transport Type", NK_TEXT_LEFT);
        nk_layout_row_dynamic(ctx, 28, 1);
        const char* transports[] = { "SSE", "stdio" };
        transport = nk_combo(ctx, transports, 2, transport, 28, nk_vec2(180, 120));

        nk_layout_row_dynamic(ctx, 18, 1);
        nk_label(ctx, transport == 0 ? "URL" : "Command", NK_TEXT_LEFT);
        nk_layout_row_dynamic(ctx, 28, 1);
        if (transport == 0) {
            nk_edit_string_zero_terminated(ctx, NK_EDIT_FIELD, endpoint,
                sizeof(endpoint), nk_filter_default);
        } else {
            nk_edit_string_zero_terminated(ctx, NK_EDIT_FIELD, command,
                sizeof(command), nk_filter_default);
        }

        if (transport == 1) {
            nk_layout_row_dynamic(ctx, 18, 1);
            nk_label(ctx, "Arguments", NK_TEXT_LEFT);
            nk_layout_row_dynamic(ctx, 28, 1);
            nk_edit_string_zero_terminated(ctx, NK_EDIT_FIELD, arguments[0], sizeof(arguments[0]), nk_filter_default);
        }

        // nk_layout_row_dynamic(ctx, 30, 1);
        // if (nk_button_label(ctx, connected ? "Disconnect" : "Connect")) {
        //     // Connection handling is intentionally not wired in the UI shell.
        //     connected = false;
        // }

        nk_layout_row_dynamic(ctx, 30, 1);

        mcp_client_state state = mcp
            ? mcp_lib_get_state(mcp)
            : MCP_STATE_DISCONNECTED;

        if (nk_button_label(ctx,
            state == MCP_STATE_CONNECTED ||
            state == MCP_STATE_CONNECTING ||
            state == MCP_STATE_DISCONNECTING
                ? "Disconnect"
                : "Connect"))
        {
            if (state == MCP_STATE_CONNECTED ||
                state == MCP_STATE_CONNECTING)
            {
                mcp_lib_disconnect(mcp);
            }
            else if (state == MCP_STATE_DISCONNECTED ||
                    state == MCP_STATE_ERROR)
            {
                connection_error[0] = '\0';

                if (transport == 0)
                {
                    mcp_lib_connect_sse(mcp, endpoint);
                }
                else
                {
                    mcp_lib_connect_stdio(mcp, command, arguments[0]);
                }
            }
        }        

        nk_layout_row_dynamic(ctx, 22, 1);
        nk_label_colored(ctx, connected ? "● Connected" : "● Disconnected", NK_TEXT_CENTERED,
            connected ? rgb(65, 190, 120) : rgb(115, 125, 145));

        if (connection_error[0])
        {
            nk_layout_row_dynamic(ctx, 45, 1);
            nk_label_colored(ctx, connection_error, NK_TEXT_LEFT, rgb(230, 100, 100));
        }

        nk_layout_space_begin(ctx, NK_STATIC, height - 310.0f, 1);
        nk_layout_space_push(ctx, nk_rect(7, height - 36, 190, 28));
        const char* themes[] = { "System", "Dark", "Light" };
        theme = nk_combo(ctx, themes, 3, theme, 26, nk_vec2(180, 100));
        nk_layout_space_end(ctx);
    }
    nk_end(ctx);
}

void draw_navigation(struct nk_context* ctx)
{
    nk_layout_row_dynamic(ctx, 34, PANEL_COUNT);
    for (int i = 0; i < PANEL_COUNT; ++i) {
        nk_bool result = active_panel == i;
        if (nk_selectable_label(ctx, panel_names[i], NK_TEXT_CENTERED, &result)) {
            active_panel = i;
        }
    }
}

void draw_tools(struct nk_context* ctx, float x, float y, float w, float h)
{
    nk_layout_row_dynamic(ctx, 30, 1);

    if (nk_button_label(ctx, "List Tools"))
    {
        request_tools();
    }

    nk_layout_row_dynamic(ctx, 30, 1);

    if (nk_button_label(ctx, "Clear"))
    {
        tools_json[0] = '\0';
        json_free(tools_obj);
        tools_obj = NULL;
        tool_selected = NULL;
    }

    nk_layout_row_dynamic(ctx, h - 145.0f - 60.0f, 1);
    if (nk_group_begin(ctx, "tools_output", NK_WINDOW_BORDER)) {

        if (!connected)
        {
            nk_label(ctx, "Not connected", NK_TEXT_LEFT);
        }
        else if (!tools_json[0])
        {
            nk_label(ctx, "No tools loaded", NK_TEXT_LEFT);
        }
        else
        {
            nk_layout_row_dynamic(ctx, 30, 1);
            nk_label(ctx, "Tools response:", NK_TEXT_LEFT);
            
            //nk_layout_row_dynamic(ctx, h - 125.0f, 1);
            // nk_group_begin(ctx, "tools_json",  NK_WINDOW_BORDER);

            if(tools_obj) 
            {
                // Get tools array 
                struct json_value *tools_arr = json_object_get(tools_obj, "tools");

                // Make an array of tools buttons
                int tool_count = json_array_count(tools_arr);
                for(int i=0; i<tool_count; ++i)
                {
                    struct json_value *tool = json_array_get(tools_arr, i);
                    if(tool) {
                        nk_layout_row_dynamic(ctx, 30, 1);
                        struct json_value * tool_name = json_object_get(tool, "name");
                        struct json_value * tool_desc = json_object_get(tool, "description");
                        if(nk_widget_is_hovered(ctx)== nk_true) 
                            add_tooltip(ctx, json_string_get(tool_desc));

                        // Clicking this updated the Tool panel with the correct data
                        if (nk_button_label(ctx, json_string_get(tool_name)))
                        {
                            tool_selected = tool;
                            tool_cmd_result[0] = '\0';
                        }
                    }
                }
                // nk_layout_row_dynamic(ctx, h - 145.0f, 1);
                // nk_text_wrap(ctx, tools_json, (int)strlen(tools_json));
            }
            // nk_group_end(ctx);
        }
    }
    nk_group_end(ctx);

    (void)x;
    (void)y;
    (void)w;
}

void draw_tool_cmd(struct nk_context* ctx)
{
    // Check if the tool has an inputSchema
    struct json_value *ischema = json_object_get(tool_selected, "inputSchema");
    if(ischema) {
        struct json_value *ischema_type = json_object_get(ischema, "type");
        struct json_value *ischema_properties = json_object_get(ischema, "properties");

        // These are effectively the arguments for the command
        struct json_value *args = json_object_get(tool_selected, "arguments");
        if(args == NULL) {
            args = json_object_new();
            json_object_set( tool_selected, "arguments", args);
        }

        if(ischema_type && ischema_properties)
        {
            int index = 0;
            char *key = NULL;
            struct json_value *val = NULL;
            int ia = 1;
            static int pintegers[10];
            
            while( json_object_iter(ischema_properties, &index, &key, &val) == 1)
            {
                if(key && val) {
                    struct json_value *ptype = json_object_get(val, "type");

                    // if(ptype) {
                    //     const char *ptype_str = json_string_get(ptype);
                    //     nk_layout_row_dynamic(ctx, 24, 1);
                    //     nk_label(ctx, ptype_str, NK_TEXT_LEFT);
                    // }

                    if (strcmp(json_string_get(ptype), "string") == 0) {

                        nk_layout_row_dynamic(ctx, 24, 1);
                        nk_label(ctx, key, NK_TEXT_LEFT);

                        struct json_value *desc = json_object_get(val, "description");
                        if(desc) {
                            const char *desc_str = json_string_get(desc);
                            //snprintf(arguments[ia], strlen(desc_str), "%s", desc_str );
                        }

                        nk_layout_row_dynamic(ctx, 26, 1);
                        nk_edit_string_zero_terminated(ctx, NK_EDIT_BOX, arguments[ia], sizeof(arguments[ia]), nk_filter_default);

                        json_object_set( args, key, json_string_new(arguments[ia]));
                        ia++;
                    }
                    else if (strcmp(json_string_get(ptype), "integer") == 0) {
                        nk_layout_row_dynamic(ctx, 26, 1);
                        pintegers[index] = nk_propertyi(ctx, key, 1, pintegers[index], 1024, 1, 0.1f);
                        json_object_set( args, key, json_number_new((double)pintegers[index]));
                    }
                }
            }
        }
    }

    nk_layout_row_dynamic(ctx, 30, 1);
    if( nk_button_label(ctx, "Run Tool") ) {
        // Build the params to call request tool.
        struct json_value *params = json_object_new();

        json_object_set(params, "name", json_object_get(tool_selected, "name"));
        json_object_set(params, "arguments", json_object_get(tool_selected, "arguments"));

        request_tool_cmd( json_encode(params) );
    }

    nk_layout_row_dynamic(ctx, 24, 1);
    nk_label(ctx, "Tool Result", NK_TEXT_LEFT);
    if( tool_cmd_result ) {
        nk_layout_row_dynamic(ctx, 145.0f, 1);
        nk_text_wrap(ctx, tool_cmd_result, (int)strlen(tool_cmd_result));
    }

    nk_layout_row_dynamic(ctx, 120, 1);
    nk_label(ctx, "No result yet", NK_TEXT_LEFT);
}

void draw_panel(struct nk_context* ctx, float width, float height)
{
    // nk_layout_row_dynamic(ctx, 34, 1);
    draw_navigation(ctx);

    nk_layout_row_dynamic(ctx, height - 50.0f, 1);
    if (nk_group_begin(ctx, "workspace", NK_WINDOW_BORDER)) {
        nk_layout_row_dynamic(ctx, 30, 1);
        nk_label(ctx, panel_names[active_panel], NK_TEXT_LEFT);

        if (active_panel == PANEL_TOOLS) {
            nk_layout_row_template_begin(ctx, height - 110.0f);
            nk_layout_row_template_push_static(ctx, width * 0.49f);
            nk_layout_row_template_push_dynamic(ctx);
            nk_layout_row_template_end(ctx);

            if (nk_group_begin(ctx, "tool_list", NK_WINDOW_BORDER)) {
                draw_tools(ctx, 0, 0, width * 0.49f, height);
            }
            nk_group_end(ctx);

            if(tool_selected) {
                if (nk_group_begin(ctx, "tool_detail", NK_WINDOW_BORDER)) {
                    draw_tool_cmd(ctx);
                }
                nk_group_end(ctx);
            }
        } else {
            nk_layout_row_dynamic(ctx, 28, 1);
            nk_label(ctx, "Connect to an MCP server to inspect this panel.", NK_TEXT_LEFT);
        }
    }
    nk_group_end(ctx);
}

void draw_bottom(struct nk_context* ctx, float width, float height)
{
    nk_layout_row_template_begin(ctx, height);
    nk_layout_row_template_push_dynamic(ctx);
    nk_layout_row_template_push_dynamic(ctx);
    nk_layout_row_template_end(ctx);

    if (nk_group_begin(ctx, "History", NK_WINDOW_BORDER)) {
        nk_layout_row_dynamic(ctx, 24, 1);
        nk_label(ctx, "History", NK_TEXT_LEFT);

        int index = 0;
        struct json_value * event = NULL;
        while( json_array_iter(event_history, &index, &event) == 1 ) {

            struct json_value * einfo = json_object_get(event, "event_info");
            const char * einfo_str = json_string_get(einfo);
            if (nk_tree_push(ctx, NK_TREE_TAB, einfo_str, NK_MINIMIZED)) {

                const char * data = json_encode(event);
                nk_layout_row_dynamic(ctx, 80, 1);
                nk_text_wrap(ctx, data, (int)strlen(data));
                nk_tree_pop(ctx);
            }
        }
    }
    nk_group_end(ctx);

    if (nk_group_begin(ctx, "Server Notifications", NK_WINDOW_BORDER)) {
        nk_layout_row_dynamic(ctx, 24, 1);
        nk_label(ctx, "Server Notifications", NK_TEXT_LEFT);
        nk_layout_row_dynamic(ctx, 22, 1);
        nk_label(ctx, "No notifications yet", NK_TEXT_LEFT);
    }
    nk_group_end(ctx);
    (void)width;
}

void ui_draw(int width, int height)
{
    process_mcp_events();

    struct nk_context* ctx = snk_new_frame();
    if (!ctx) return;

    draw_sidebar(ctx, (float)(height));

    const float workspace_x = 210.0f;
    const float bottom_h = 210.0f;
    const float workspace_h = (float)(height) - bottom_h;

    if (nk_begin(ctx, "main_workspace",
        nk_rect(workspace_x, 0, (float)(width) - workspace_x, workspace_h),
        NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_BACKGROUND))
    {
        draw_panel(ctx, (float)(width) - workspace_x, workspace_h + 30.0f);
    }
    nk_end(ctx);

    if (nk_begin(ctx, "bottom_panels",
        nk_rect(workspace_x, workspace_h, (float)(width) - workspace_x, bottom_h + 30.0f),
        NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_BACKGROUND))
    {
        draw_bottom(ctx, (float)(width) - workspace_x, bottom_h);
    }
    nk_end(ctx);
}

void ui_init(void)
{
    sapp_show_mouse(false);
    stm_setup();
    event_history = json_array_new();
    error_history = json_array_new();

    set_style();
    mcp = mcp_lib_create();
}

void ui_shutdown(void)
{
    json_free(error_history);
    json_free(event_history);
    
    if (mcp)
    {
        mcp_lib_destroy(mcp);
        mcp = NULL;
    }
}