#pragma once
#include <string>

#include "cunductor/json.h"

namespace cunductor::helper {

constexpr int kLongReadMs = 10000;      // a large project or plug-in takes many short UI turns

// The sentences that go with the mod's results. They never contain a name from the project.
std::string projectText(const Json& result);
std::string pluginText(const Json& result, bool oneParameter);
std::string notesText(const Json& result);
std::string songText(const Json& result);
std::string audioText(const Json& result);
std::string findText(const Json& result);
std::string hearText(const Json& result);
std::string metersText(const Json& result);

} // namespace cunductor::helper
