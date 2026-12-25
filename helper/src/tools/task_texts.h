#pragma once
#include <string>

#include "../target.h"

namespace cunductor::helper {

// The sentence that goes with a task: what it means and what to do next. Never contains a name from the project.
std::string taskText(const Json& result);
// The mod's answer about a task as a tool's result.
ToolResult taskAnswer(const Asked& asked);

} // namespace cunductor::helper
