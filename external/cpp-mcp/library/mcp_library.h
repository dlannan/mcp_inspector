// TBD - mcp C api library

#ifndef MCP_LIBRARY_H
#define MCP_LIBRARY_H

#include <stddef.h>

#include "mcp_server.h"

#define MCP_API __declspec(dllexport)
#define MCP_CALL __cdecl

#ifdef __cplusplus
extern "C" {
#endif

// C API here

MCP_API int MCP_CALL mcp_lib_test(void);

#ifdef __cplusplus
}
#endif

#endif // MCP_LIBRARY_H