#pragma once
#include "../target.h"

namespace cunductor::helper {

// Asks for a task's status until it is over, at most for waitMs; 0 = once. Waiting is done here, with short questions, so it holds
// up nothing in Cubase.
Asked askUntilOver(const Json& arguments, const Request& status, DWORD waitMs, HANDLE cancel);

} // namespace cunductor::helper
