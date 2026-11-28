# MCP Inspector shell

A first-pass native C++ desktop shell for the MCP Inspector, using:

- sokol_app
- sokol_gfx
- sokol_nuklear
- cpp-mcp (linked as a library; not wired into this UI-only milestone yet)

## Dependencies

Place the upstream headers in:

- `external/sokol/`: `sokol_app.h`, `sokol_gfx.h`, `sokol_glue.h`
- `external/sokol_nuklear/`: `sokol_nuklear.h`

The Sokol Nuklear backend also expects the Sokol headers and the Nuklear header
as required by the version of `sokol_nuklear.h` you choose. Follow that
upstream header's setup instructions and add the Nuklear include directory.

Build with CMake, providing `CPP_MCP_INCLUDE_DIR` and `CPP_MCP_LIBRARY` when
ready to link cpp-mcp. The current shell deliberately does not include or call
cpp-mcp yet.

## Important

This is a layout scaffold, not a finished/verified build. Sokol and
sokol_nuklear APIs can vary between revisions; pin the exact header revisions
you use and adjust backend initialization to match them. The connection button
and panel actions are placeholders at this stage.
