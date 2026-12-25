// Are a tool's arguments what its schema asks for?
#pragma once
#include <string>

#include "cunductor/json.h"

namespace cunductor::helper {

// What is wrong, with everything a model needs to call again rightly; "" = nothing. Names what exists, never what was sent: that
// text is the client's. Knows the parts of JSON Schema our tools use: type, properties, required, enum, items, and anyOf where
// "kind" tells the alternatives apart.
std::string argumentError(const Json& schema, const Json& args);

} // namespace cunductor::helper
