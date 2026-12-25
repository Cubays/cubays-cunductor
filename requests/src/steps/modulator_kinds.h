// The modulators of Cubase and what can be set in them, also while none is on the track, in the form of the strip modules. As Cubase
// 16.0.10 has them; without what only its window needs.
#pragma once
#include <span>
#include <string>

#include "strip_modules.h"

namespace cunductor::requests {

std::span<const StripModule> modulatorList();
const StripModule* modulatorCalled(const std::string& name);    // NULL = not known here
const char* onlyInWindow(const std::string& name);              // what of it can only be set in its window, "curve"; NULL = nothing

} // namespace cunductor::requests
