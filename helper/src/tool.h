// What a tool is. A new one: its own file in tools/, one line in tools.cpp.
#pragma once
#include <windows.h>

#include <string>
#include <vector>

#include "cunductor/json.h"

namespace cunductor::helper {

struct ToolResult {
    Json data;                  // an object; its "message" says in a sentence what the client should know
    bool isError = false;       // the client did not get what it asked for
    Json more = Json();         // further blocks for the client's model, as MCP has them: a list of text and audio

    static ToolResult error(const char* status, std::string message)
    {
        return { Json::object().set("status", status).set("message", std::move(message)), true };
    }
};

struct Caller {
    HANDLE cancel = nullptr;    // set when the client no longer wants the answer
    std::string client;         // the program's name as it gives it, may be ""
};

struct Tool {
    const char* name;
    const char* title;
    const char* description;
    enum class Effect { Reads, Harmless, Changes } effect;      // Harmless: it does something, but nothing in the project is lost by it
    Json (*inputSchema)();
    // Any thread, several at once.
    ToolResult (*call)(const Json& arguments, const Caller& caller);
    // Where inputSchema leaves out what a model has to look up: the whole of it, which a call is checked against, and what it is
    // told when that finds something.
    Json (*fullSchema)() = nullptr;
    ToolResult (*refuse)(const Json& arguments, std::string why) = nullptr;
};

const std::vector<Tool>& allTools();

} // namespace cunductor::helper
