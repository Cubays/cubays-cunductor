// JSON from files: the wire piece's strict parser behind limits on count, so that no file can make it slow or use up memory.
#pragma once
#include <optional>
#include <string>
#include <string_view>

#include "cunductor/json.h"

namespace cunductor::presets {

// `error` may be NULL.
std::optional<Json> parseBounded(std::string_view text, std::string* error);

// The members of the outer object that stand before the member `stop`, for reading the start of a large file.
// Empty when `stop` does not come within `text`.
std::optional<Json> parseUntil(std::string_view text, std::string_view stop);

} // namespace cunductor::presets
