#pragma once
#include <string>

#include "../instances.h"
#include "cunductor/context_message.h"

namespace cunductor::helper {

// The sentence that goes with a context. Never contains a name from the project.
std::string contextText(const ContextMessage& m);
// Everything the tool returns.
Json contextAnswer(const ContextMessage& m, const Instance& instance);

} // namespace cunductor::helper
