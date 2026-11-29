#define SOKOL_IMPL

#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_time.h"

#define NK_INCLUDE_FIXED_TYPES
#define NK_INCLUDE_STANDARD_IO
#define NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_VERTEX_BUFFER_OUTPUT
#define NK_INCLUDE_FONT_BAKING
#define NK_INCLUDE_DEFAULT_FONT
#define NK_INCLUDE_STANDARD_VARARGS
#define NK_IMPLEMENTATION

#define NK_SINGLE_FILE
#include "nuklear.h"
#define SOKOL_NUKLEAR_IMPL
#include "sokol_nuklear.h"

#include "sokol_glue.h"
#include "sokol_log.h"

#include "app.h"
#include "ui/ui.h"

void app_init(void)
{
    static sg_desc desc;
    desc.environment = sglue_environment();
    desc.logger.func = slog_func;
    sg_setup(&desc);

    static snk_desc_t nkdesc;
    nkdesc.dpi_scale = sapp_dpi_scale();
    nkdesc.logger.func = slog_func;
    snk_setup(&nkdesc);

    ui_init();
}

void app_frame(void)
{
    const int width = sapp_width();
    const int height = sapp_height();

    sg_begin_pass(&(sg_pass){ 
        .action.colors[0].load_action = SG_LOADACTION_CLEAR,
        .action.colors[0].clear_value.r = 0.025f,
        .action.colors[0].clear_value.g = 0.035f,
        .action.colors[0].clear_value.b = 0.060f,
        .action.colors[0].clear_value.a = 1.0f,
        .swapchain = sglue_swapchain()
    });

    ui_draw(width, height);
    snk_render(width, height);
    sg_end_pass();
    sg_commit();
}

void app_cleanup(void)
{
    ui_shutdown();
    snk_shutdown();
    sg_shutdown();
}

void app_event(const sapp_event* event)
{
    if (event) {
        ui_event(event);
        snk_handle_event(event);
    }
}

sapp_desc sokol_main(int argc, char* argv[]) {
    return (sapp_desc) {
        .init_cb        = app_init,
        .frame_cb       = app_frame,
        .cleanup_cb     = app_cleanup,
        .event_cb       = app_event,
        .width          = 1440,
        .height         = 900,
        .window_title   = "MCP Inspector",
        .icon.sokol_default     = true,
        .enable_clipboard       = true,
        .win32.console_attach   = true,
        .logger.func            = slog_func
    };
}