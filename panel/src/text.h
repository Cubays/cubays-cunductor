// Text from outside, made fit to show: cleaned, bounded and wrapped. No Cubase, no Windows.
#pragma once
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "cunductor/clean_text.h"

namespace cunductor::panel {

using Measure = std::function<float(const std::string&)>;     // width of one line

struct Wrapped {
    std::vector<std::string> lines;
    bool cut = false;           // the text did not fit, the last line ends with an ellipsis
};

// Breaks at blanks, between CJK characters, and inside a word only when it is wider than the line.
Wrapped wrapText(const std::string& text, float width, size_t maxLines, const Measure& measure);

}  // namespace cunductor::panel
