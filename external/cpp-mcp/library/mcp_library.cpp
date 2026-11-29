
#include <stdio.h>

#define MCP_LIBRARY_EXPORTS

#include "mcp_library.h"

#include "mcp_sse_client.h"
#include "mcp_stdio_client.h"
#include "mcp_tool.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace
{
    enum class JobType
    {
        CONNECT_SSE,
        CONNECT_STDIO,
        DISCONNECT,
        REQUEST,
        NOTIFICATION
    };

    struct Job
    {
        JobType type;

        uint64_t request_id = 0;

        std::string first;
        std::string second;
        std::string third;
    };

    char* duplicate_string(const std::string& value)
    {
        char* result = static_cast<char*>(malloc(value.size() + 1));

        if (result)
        {
            memcpy(result, value.c_str(), value.size() + 1);
        }

        return result;
    }

    void clear_event(mcp_event* event)
    {
        if (!event) return;

        free(event->method);
        free(event->data);
        free(event->message);

        memset(event, 0, sizeof(*event));
    }

    /*
        Quote one Windows command-line argument using the
        standard Windows CRT command-line escaping rules.
    */
    std::string quote_argument(const std::string& value)
    {
        std::string result = "\"";
        size_t slashes = 0;

        for (char c : value)
        {
            if (c == '\\')
            {
                ++slashes;
            }
            else if (c == '"')
            {
                result.append(slashes * 2 + 1, '\\');
                result += '"';
                slashes = 0;
            }
            else
            {
                result.append(slashes, '\\');
                slashes = 0;
                result += c;
            }
        }

        result.append(slashes * 2, '\\');
        result += '"';

        return result;
    }

    std::string build_command(
        const std::string& command,
        const mcp::json& arguments)
    {
        std::string result = quote_argument(command);

        if (!arguments.is_array())
        {
            throw std::runtime_error(
                "stdio arguments must be a JSON array");
        }

        for (const auto& argument : arguments)
        {
            if (!argument.is_string())
            {
                throw std::runtime_error(
                    "stdio arguments must contain strings");
            }

            result += " ";
            result += quote_argument(argument.get<std::string>());
        }

        return result;
    }

    bool split_sse_url(
        const std::string& url,
        std::string& base_url,
        std::string& endpoint)
    {
        const size_t scheme = url.find("://");

        if (scheme == std::string::npos)
        {
            return false;
        }

        const size_t path = url.find('/', scheme + 3);

        if (path == std::string::npos)
        {
            base_url = url;
            endpoint = "/sse";
        }
        else
        {
            base_url = url.substr(0, path);
            endpoint = url.substr(path);
        }

        return !base_url.empty() && !endpoint.empty();
    }
}

/* ---------------------------------------------------------
   Client implementation
   --------------------------------------------------------- */

struct mcp_client
{
    std::mutex mutex;
    std::condition_variable condition;

    std::queue<Job> jobs;
    std::deque<mcp_event> events;

    std::thread worker;

    std::unique_ptr<mcp::client> client;

    std::atomic<mcp_client_state> state{
        MCP_STATE_DISCONNECTED
    };

	std::vector<mcp::tool> tools;

    bool stopping = false;

    uint64_t next_request_id = 1;

    std::string last_error;

    void push_event(mcp_event_type type)
    {
        mcp_event event = {};
        event.type = type;

        std::lock_guard<std::mutex> lock(mutex);
        events.push_back(event);
    }

    void push_error(
        const std::string& message,
        int error_code = 0)
    {
        mcp_event event = {};

        event.type = MCP_EVENT_ERROR;
        event.message = duplicate_string(message);
        event.error_code = error_code;

        {
            std::lock_guard<std::mutex> lock(mutex);

            last_error = message;
            events.push_back(event);
        }

        state = MCP_STATE_ERROR;
    }

    void push_response(
        uint64_t request_id,
        const std::string& method,
        const std::string& data)
    {
        mcp_event event = {};

        event.type = MCP_EVENT_RESPONSE;
        event.request_id = request_id;
        event.method = duplicate_string(method);
        event.data = duplicate_string(data);

        std::lock_guard<std::mutex> lock(mutex);
        events.push_back(event);
    }

    bool enqueue(const Job& job)
    {
        {
            std::lock_guard<std::mutex> lock(mutex);

            if (stopping)
            {
                return false;
            }

            jobs.push(job);
        }

        condition.notify_one();
        return true;
    }

    void run()
    {
        for (;;)
        {
            Job job;

            {
                std::unique_lock<std::mutex> lock(mutex);

                condition.wait(lock, [this]()
                {
                    return stopping || !jobs.empty();
                });

                if (stopping)
                {
                    break;
                }

                job = std::move(jobs.front());
                jobs.pop();
            }

            try
            {
                process_job(job);
            }
			catch (const mcp::mcp_exception& e)
			{
				push_error(e.what(), static_cast<int>(e.code()));

				if (client)
					state = MCP_STATE_CONNECTED;
			}
			catch (const std::exception& e)
			{
				push_error(e.what());

				if (client)
					state = MCP_STATE_CONNECTED;
			}
			catch (...)
			{
				push_error("Unknown MCP library error");

				if (client)
					state = MCP_STATE_CONNECTED;
			}			
        }

        client.reset();
        state = MCP_STATE_DISCONNECTED;
    }

    void process_job(const Job& job)
    {
        switch (job.type)
        {
            case JobType::CONNECT_SSE:
            {
                connect_sse(job.first);
                break;
            }

            case JobType::CONNECT_STDIO:
            {
                connect_stdio(job.first, job.second);
                break;
            }

            case JobType::DISCONNECT:
            {
                disconnect();
                break;
            }

            case JobType::REQUEST:
            {
                process_request(job);
                break;
            }

            case JobType::NOTIFICATION:
            {
                process_notification(job);
                break;
            }
        }
    }

    void connect_sse(const std::string& url)
    {
        if (client)
        {
            throw std::runtime_error(
                "Client is already connected");
        }

        std::string base_url;
        std::string endpoint;

        if (!split_sse_url(url, base_url, endpoint))
        {
            throw std::runtime_error(
                "Invalid SSE URL");
        }

        auto sse = std::make_unique<mcp::sse_client>(
            base_url,
            endpoint);

        sse->set_timeout(10);

        if (!sse->initialize(
            "MCP Inspector",
            "1.0.0"))
        {
            throw std::runtime_error(
                "Failed to initialize SSE connection");
        }

        client = std::move(sse);

        state = MCP_STATE_CONNECTED;

        push_event(MCP_EVENT_CONNECTED);
    }

    void connect_stdio(
        const std::string& command,
        const std::string& arguments_json)
    {
        if (client)
        {
            throw std::runtime_error(
                "Client is already connected");
        }

        mcp::json arguments = mcp::json::array();

        if (!arguments_json.empty())
        {
            arguments = mcp::json::parse(arguments_json);
        }

        std::string full_command =
            build_command(command, arguments);

        auto stdio = std::make_unique<mcp::stdio_client>(
            full_command);

        if (!stdio->initialize(
            "MCP Inspector",
            "1.0.0"))
        {
            throw std::runtime_error(
                "Failed to initialize stdio connection");
        }

        client = std::move(stdio);

        state = MCP_STATE_CONNECTED;

        push_event(MCP_EVENT_CONNECTED);
    }

	void disconnect()
	{
		client.reset();

		{
			std::lock_guard<std::mutex> lock(mutex);
			tools.clear();
		}

		state = MCP_STATE_DISCONNECTED;

		push_event(MCP_EVENT_DISCONNECTED);
	}

	void process_request(const Job& job)
	{
		if (!client || !client->is_running())
		{
			throw std::runtime_error(
				"MCP client is not connected");
		}

		// Use cpp-mcp's typed tool API for tools/list.
		if (job.first == "tools/list")
		{
			std::vector<mcp::tool> updated = client->get_tools();

			mcp::json result = mcp::json::object();
			result["tools"] = mcp::json::array();

			for (const auto& tool : updated)
			{
				result["tools"].push_back(tool.to_json());
			}

			{
				std::lock_guard<std::mutex> lock(mutex);
				tools = std::move(updated);
			}

			push_response(
				job.request_id,
				job.first,
				result.dump());

			return;
		}

		// Normal request handling.
		mcp::json params = mcp::json::object();

		if (!job.second.empty())
		{
			params = mcp::json::parse(job.second);
		}

		mcp::response response =
			client->send_request(job.first, params);

		push_response(
			job.request_id,
			job.first,
			response.to_json().dump());
	}

    void process_notification(const Job& job)
    {
        if (!client || !client->is_running())
        {
            throw std::runtime_error(
                "MCP client is not connected");
        }

        mcp::json params = mcp::json::object();

        if (!job.second.empty())
        {
            params = mcp::json::parse(job.second);
        }

        client->send_notification(job.first, params);

        push_response(
            job.request_id,
            job.first,
            "{\"sent\":true}");
    }
};


/* ---------------------------------------------------------
   Library
   --------------------------------------------------------- */

MCP_API int MCP_CALL mcp_lib_test(void)
{
    printf("Library Test.\n");
    return 0;
}


/* ---------------------------------------------------------
   Client lifecycle
   --------------------------------------------------------- */

MCP_API mcp_client* MCP_CALL mcp_lib_create(void)
{
    try
    {
        auto* client = new mcp_client();

        client->worker = std::thread(
            [client]()
            {
                client->run();
            });

        return client;
    }
    catch (...)
    {
        return nullptr;
    }
}

MCP_API void MCP_CALL mcp_lib_destroy(
    mcp_client* client)
{
    if (!client) return;

    {
        std::lock_guard<std::mutex> lock(client->mutex);

        client->stopping = true;

        // Discard queued work. The currently executing
        // operation will finish before the worker exits.
        while (!client->jobs.empty())
        {
            client->jobs.pop();
        }
    }

    client->condition.notify_one();

    if (client->worker.joinable())
    {
        client->worker.join();
    }

    for (auto& event : client->events)
    {
        clear_event(&event);
    }

    delete client;
}


/* ---------------------------------------------------------
   Connection
   --------------------------------------------------------- */

MCP_API int MCP_CALL mcp_lib_connect_sse(
    mcp_client* client,
    const char* url)
{
    if (!client || !url || !url[0])
        return -1;

	if (client->state != MCP_STATE_DISCONNECTED &&
		client->state != MCP_STATE_ERROR)
	{
		return -1;
	}		

    client->state = MCP_STATE_CONNECTING;

    Job job = {};
    job.type = JobType::CONNECT_SSE;
    job.first = url;

    if (!client->enqueue(job))
    {
        client->state = MCP_STATE_DISCONNECTED;
        return -1;
    }

    return 0;
}

MCP_API int MCP_CALL mcp_lib_connect_stdio(
    mcp_client* client,
    const char* command,
    const char* arguments_json)
{
    if (!client || !command || !command[0])
        return -1;

	if (client->state != MCP_STATE_DISCONNECTED &&
		client->state != MCP_STATE_ERROR)
	{
		return -1;
	}

    client->state = MCP_STATE_CONNECTING;

    Job job = {};
    job.type = JobType::CONNECT_STDIO;
    job.first = command;
    job.second = arguments_json ? arguments_json : "[]";

    if (!client->enqueue(job))
    {
        client->state = MCP_STATE_DISCONNECTED;
        return -1;
    }

    return 0;
}

MCP_API int MCP_CALL mcp_lib_disconnect(
    mcp_client* client)
{
    if (!client)
        return -1;

    if (client->state == MCP_STATE_DISCONNECTED)
        return 0;

    client->state = MCP_STATE_DISCONNECTING;

    Job job = {};
    job.type = JobType::DISCONNECT;

    return client->enqueue(job) ? 0 : -1;
}

MCP_API mcp_client_state MCP_CALL mcp_lib_get_state(
    mcp_client* client)
{
    if (!client)
        return MCP_STATE_DISCONNECTED;

    return client->state.load();
}


/* ---------------------------------------------------------
   Requests
   --------------------------------------------------------- */

MCP_API int MCP_CALL mcp_lib_request(
    mcp_client* client,
    const char* method,
    const char* params_json,
    uint64_t* request_id)
{
    if (!client || !method || !method[0])
        return -1;

    if (client->state != MCP_STATE_CONNECTED)
        return -1;

    Job job = {};
    job.type = JobType::REQUEST;
    job.first = method;
    job.second = params_json ? params_json : "";

    {
        std::lock_guard<std::mutex> lock(client->mutex);
        job.request_id = client->next_request_id++;
    }

    if (request_id)
    {
        *request_id = job.request_id;
    }

    return client->enqueue(job) ? 0 : -1;
}

MCP_API int MCP_CALL mcp_lib_notification(
    mcp_client* client,
    const char* method,
    const char* params_json)
{
    if (!client || !method || !method[0])
        return -1;

    if (client->state != MCP_STATE_CONNECTED)
        return -1;

    Job job = {};
    job.type = JobType::NOTIFICATION;
    job.first = method;
    job.second = params_json ? params_json : "";

    {
        std::lock_guard<std::mutex> lock(client->mutex);
        job.request_id = client->next_request_id++;
    }

    return client->enqueue(job) ? 0 : -1;
}


/* ---------------------------------------------------------
   Events
   --------------------------------------------------------- */

MCP_API int MCP_CALL mcp_lib_poll_event(
    mcp_client* client,
    mcp_event* event)
{
    if (!client || !event)
        return -1;

    //clear_event(event);

    std::lock_guard<std::mutex> lock(client->mutex);

    if (client->events.empty())
        return 0;

    *event = client->events.front();
    client->events.pop_front();

    return 1;
}

MCP_API void MCP_CALL mcp_lib_event_free(
    mcp_event* event)
{
    clear_event(event);
}


/* ---------------------------------------------------------
   Errors
   --------------------------------------------------------- */

MCP_API const char* MCP_CALL mcp_lib_get_error(
    mcp_client* client)
{
    if (!client)
        return "Invalid MCP client";

    thread_local std::string error;

    {
        std::lock_guard<std::mutex> lock(client->mutex);
        error = client->last_error;
    }

    return error.c_str();
}

MCP_API size_t MCP_CALL mcp_lib_get_tool_count(
    mcp_client* client)
{
    if (!client)
        return 0;

    std::lock_guard<std::mutex> lock(client->mutex);

    return client->tools.size();
}


MCP_API int MCP_CALL mcp_lib_get_tool(
    mcp_client* client,
    size_t index,
    mcp_tool_info* tool)
{
    if (!client || !tool)
        return -1;

    std::lock_guard<std::mutex> lock(client->mutex);

    if (index >= client->tools.size())
        return -1;

    const auto& source = client->tools[index];

    mcp_tool_info result = {};

    result.name = duplicate_string(source.name);
    result.description = duplicate_string(source.description);
    result.input_schema = duplicate_string(
        source.parameters_schema.dump(2));

    if (!source.annotations.is_null() &&
        !source.annotations.empty())
    {
        result.annotations = duplicate_string(
            source.annotations.dump(2));
    }
    else
    {
        result.annotations = duplicate_string("");
    }

    if (!result.name ||
        !result.description ||
        !result.input_schema ||
        !result.annotations)
    {
        free(result.name);
        free(result.description);
        free(result.input_schema);
        free(result.annotations);

        return -1;
    }

    *tool = result;

    return 0;
}


MCP_API void MCP_CALL mcp_lib_tool_info_free(
    mcp_tool_info* tool)
{
    if (!tool)
        return;

    free(tool->name);
    free(tool->description);
    free(tool->input_schema);
    free(tool->annotations);

    memset(tool, 0, sizeof(*tool));
}