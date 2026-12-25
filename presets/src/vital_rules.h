// Which preset Vital can be given. Broken JSON and values of a wrong kind make it open a native message box, which would block
// Cubase; wrong lengths make it read or write past its buffers; a preset from a newer version it ignores without a word.
#pragma once
#include <optional>
#include <string>

#include "cunductor/json.h"

namespace cunductor::presets::vital {

// What is wrong with a preset as such; empty = nothing.
std::optional<std::string> findFault(const Json& preset);
// What is wrong with it for the running plug-in, whose own document is `current`.
std::optional<std::string> findMismatch(const Json& preset, const Json& current);

// By major and minor version, as Vital does.
bool isNewer(const std::string& version, const std::string& than);

} // namespace cunductor::presets::vital
