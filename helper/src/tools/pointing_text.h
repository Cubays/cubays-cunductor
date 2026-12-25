#pragma once
#include <string>

#include "cunductor/json.h"

namespace cunductor::helper {

// The sentence for "pointing" of a context, "" when nothing says which bars are meant. Never contains a name from the project.
std::string pointingText(const Json& pointing);

} // namespace cunductor::helper
