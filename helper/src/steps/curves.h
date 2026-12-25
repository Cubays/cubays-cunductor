// What the steps on curves have in common.
#pragma once
#include "cunductor/json.h"

namespace cunductor::helper::steps {

void setRange(Json& properties, const char* points);       // "points", "from" and "to"
void setValue(Json& properties);                            // "track", "value", "send" or "plugin", "parameter"
Json placeProperty(const char* description);                // [bar, beat]

} // namespace cunductor::helper::steps
