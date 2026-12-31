// Which Cubase a tool call is about, and what to say when that cannot be told or it does not answer. Every tool goes through this.
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "cubase_link.h"
#include "instances.h"
#include "tool.h"

namespace cunductor::helper {

// The "instance" argument, for a tool's input schema.
Json instanceProperty();

struct Asked {
    std::optional<Instance> instance;       // set when it answered
    Json result;                            // the mod's result, or
    ToolResult refusal;                     // what the tool returns instead
};

// A tool runs synchronously on one worker, even when it polls Cubase several times.
inline thread_local bool checkAudioPaths = false;

// Finds the Cubase that arguments["instance"] names, or the only one running, and asks its mod.
Asked askChosen(const Json& arguments, const Request& request, HANDLE cancel);

// What a tool returns when Cubase answered: status, message, instance, then everything of the result.
Json answerOf(const Asked& asked, std::string message);
Json without(const Json& arguments, std::string_view key);

// The parts of it that do not need a running Cubase.
struct Pick {
    const Instance* instance = nullptr;
    const char* status = "";                // when NULL: no_cubase, choose_instance, unknown_instance, bad_argument
};
Pick pick(const std::vector<Instance>& running, const Json& wanted);
const char* statusOf(const Answer& a);      // "ready" = there is a result
std::string sentence(const std::string& status);
Json describe(const Instance& i);

} // namespace cunductor::helper
