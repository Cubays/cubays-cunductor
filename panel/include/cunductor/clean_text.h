// Text from outside, made fit to show and to name something with.
#pragma once
#include <cstddef>
#include <string>
#include <string_view>

namespace cunductor::panel {

// Valid UTF-8 on one line: control characters, text direction controls and invisible characters are removed, line breaks and
// runs of blanks become one space, stacks of combining marks are cut. At most `maxChars` characters, an ellipsis included.
std::string cleanText(std::string_view utf8, size_t maxChars);

}  // namespace cunductor::panel
