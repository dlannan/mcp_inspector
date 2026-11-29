#ifndef MCP_INSPECTOR_UI_H
#define MCP_INSPECTOR_UI_H

void ui_init(void);
void ui_draw(int width, int height);
void ui_shutdown(void);
void ui_event(const sapp_event *event);

#endif
