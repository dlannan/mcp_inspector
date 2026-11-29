
#ifndef MCP_LIBRARY_H
#define MCP_LIBRARY_H

#include <stddef.h>
#include <stdint.h>

#ifdef MCP_LIBRARY_EXPORTS
    #define MCP_API __declspec(dllexport)
#else
    #define MCP_API __declspec(dllimport)
#endif

#define MCP_CALL __cdecl

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------
   Types
   --------------------------------------------------------- */

typedef struct mcp_client mcp_client;

typedef enum mcp_transport
{
    MCP_TRANSPORT_SSE,
    MCP_TRANSPORT_STDIO
} mcp_transport;

typedef enum mcp_client_state
{
    MCP_STATE_DISCONNECTED,
    MCP_STATE_CONNECTING,
    MCP_STATE_CONNECTED,
    MCP_STATE_DISCONNECTING,
    MCP_STATE_ERROR
} mcp_client_state;

typedef enum mcp_event_type
{
    MCP_EVENT_NONE,
    MCP_EVENT_CONNECTED,
    MCP_EVENT_DISCONNECTED,
    MCP_EVENT_ERROR,
    MCP_EVENT_RESPONSE,
    MCP_EVENT_NOTIFICATION,
    MCP_EVENT_SERVER_REQUEST
} mcp_event_type;

/*
    Event data is owned by the library.

    Release it with mcp_lib_event_free().
*/
typedef struct mcp_event
{
    mcp_event_type type;

    /* Request ID, where applicable. */
    uint64_t request_id;

    /* JSON-RPC method, if applicable. */
    char* method;

    /* JSON payload, if applicable. */
    char* data;

    /* Human-readable error information. */
    char* message;

    int error_code;

} mcp_event;


/* ---------------------------------------------------------
   Library
   --------------------------------------------------------- */

MCP_API int MCP_CALL mcp_lib_test(void);


/* ---------------------------------------------------------
   Client lifecycle
   --------------------------------------------------------- */

MCP_API mcp_client* MCP_CALL mcp_lib_create(void);

MCP_API void MCP_CALL mcp_lib_destroy( mcp_client* client );


/* ---------------------------------------------------------
   Connection
   --------------------------------------------------------- */

MCP_API int MCP_CALL mcp_lib_connect_sse( mcp_client* client, const char* url );

MCP_API int MCP_CALL mcp_lib_connect_stdio( mcp_client* client, const char* command, const char* arguments_json );

MCP_API int MCP_CALL mcp_lib_disconnect( mcp_client* client );

MCP_API mcp_client_state MCP_CALL mcp_lib_get_state( mcp_client* client );


/* ---------------------------------------------------------
   Requests
   --------------------------------------------------------- */

/*
    Generic JSON-RPC request.

    params_json can be NULL when no parameters are required.
    Returns a request ID through request_id.

    Results arrive through mcp_lib_poll_event().
*/
MCP_API int MCP_CALL mcp_lib_request( mcp_client* client, const char* method, const char* params_json, uint64_t* request_id );

/*
    Send a JSON-RPC notification.
*/
MCP_API int MCP_CALL mcp_lib_notification( mcp_client* client, const char* method, const char* params_json );


/* ---------------------------------------------------------
   Events
   --------------------------------------------------------- */

/*
    Non-blocking event retrieval.

    Returns:
       1 = event available
       0 = no event available
      -1 = error

    The caller must release a retrieved event.
*/
MCP_API int MCP_CALL mcp_lib_poll_event( mcp_client* client, mcp_event* event );

MCP_API void MCP_CALL mcp_lib_event_free( mcp_event* event );


/* ---------------------------------------------------------
   Errors
   --------------------------------------------------------- */

MCP_API const char* MCP_CALL mcp_lib_get_error( mcp_client* client );

/* ---------------------------------------------------------
   Tools
   --------------------------------------------------------- */

typedef struct mcp_tool_info
{
    char* name;
    char* description;
    char* input_schema;
    char* annotations;
} mcp_tool_info;

MCP_API size_t MCP_CALL mcp_lib_get_tool_count(mcp_client* client);
MCP_API int MCP_CALL mcp_lib_get_tool( mcp_client* client, size_t index, mcp_tool_info* tool);
MCP_API void MCP_CALL mcp_lib_tool_info_free( mcp_tool_info* tool );

#ifdef __cplusplus
}
#endif

#endif // MCP_LIBRARY_H
