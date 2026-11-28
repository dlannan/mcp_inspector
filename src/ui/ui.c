#include "sokol_gfx.h"
#include "sokol_app.h"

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

enum Panel
{
    PANEL_RESOURCES,
    PANEL_PROMPTS,
    PANEL_TOOLS,
    PANEL_PING,
    PANEL_SAMPLING,
    PANEL_ROOTS,
    PANEL_COUNT
};

const char* panel_names[PANEL_COUNT] = {
    "Resources", "Prompts", "Tools", "Ping", "Sampling", "Roots"
};

int active_panel = PANEL_TOOLS;
bool connected = false;
int transport = 0;
char endpoint[256] = "http://localhost:3001/sse";
char command[256] = "";
char arguments[512] = "";
int theme = 0;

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
        nk_layout_row_dynamic(ctx, 34, 1);
        nk_label(ctx, "MCP Inspector", NK_TEXT_LEFT);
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
            nk_edit_string_zero_terminated(ctx, NK_EDIT_FIELD, arguments,
                sizeof(arguments), nk_filter_default);
        }

        nk_layout_row_dynamic(ctx, 30, 1);
        if (nk_button_label(ctx, connected ? "Disconnect" : "Connect")) {
            // Connection handling is intentionally not wired in the UI shell.
            connected = false;
        }

        nk_layout_row_dynamic(ctx, 22, 1);
        nk_label_colored(ctx, connected ? "● Connected" : "● Disconnected", NK_TEXT_CENTERED,
            connected ? rgb(65, 190, 120) : rgb(115, 125, 145));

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
    nk_layout_row_dynamic(ctx, 24, 1);
    nk_label(ctx, "Tools", NK_TEXT_LEFT);
    nk_layout_row_dynamic(ctx, 30, 1);
    nk_button_label(ctx, "List Tools");
    nk_layout_row_dynamic(ctx, 30, 1);
    nk_button_label(ctx, "Clear");

    nk_layout_row_dynamic(ctx, 28, 1);
    nk_label(ctx, "No tools loaded", NK_TEXT_LEFT);
    (void)x; (void)y; (void)w; (void)h;
}

void draw_panel(struct nk_context* ctx, float width, float height)
{
    nk_layout_row_dynamic(ctx, 34, 1);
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

            if (nk_group_begin(ctx, "tool_detail", NK_WINDOW_BORDER)) {
                nk_layout_row_dynamic(ctx, 24, 1);
                nk_label(ctx, "Select a tool", NK_TEXT_LEFT);
                nk_layout_row_dynamic(ctx, 24, 1);
                nk_label(ctx, "Tool description and input schema will appear here.",
                    NK_TEXT_LEFT);
                nk_layout_row_dynamic(ctx, 120, 1);
                nk_edit_string_zero_terminated(ctx, NK_EDIT_BOX, arguments,
                    sizeof(arguments), nk_filter_default);
                nk_layout_row_dynamic(ctx, 30, 1);
                nk_button_label(ctx, "Run Tool");
                nk_layout_row_dynamic(ctx, 24, 1);
                nk_label(ctx, "Tool Result", NK_TEXT_LEFT);
                nk_layout_row_dynamic(ctx, 120, 1);
                nk_label(ctx, "No result yet", NK_TEXT_LEFT);
            }
            nk_group_end(ctx);
        } else {
            nk_layout_row_dynamic(ctx, 28, 1);
            nk_label(ctx, "Connect to an MCP server to inspect this panel.",
                NK_TEXT_LEFT);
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
        nk_layout_row_dynamic(ctx, 22, 1);
        nk_label(ctx, "No history yet", NK_TEXT_LEFT);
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

void ui_init(void)
{
    set_style();
}

void ui_draw(int width, int height)
{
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
        draw_panel(ctx, (float)(width) - workspace_x, workspace_h);
    }
    nk_end(ctx);

    if (nk_begin(ctx, "bottom_panels",
        nk_rect(workspace_x, workspace_h, (float)(width) - workspace_x, bottom_h),
        NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_BACKGROUND))
    {
        draw_bottom(ctx, (float)(width) - workspace_x, bottom_h);
    }
    nk_end(ctx);
}

void ui_shutdown(void)
{
}
