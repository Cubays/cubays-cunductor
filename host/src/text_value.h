// From a value's text back to the value. A plug-in's own conversion proves nothing: some answer "banana" with a value. So a
// result counts only when the plug-in shows it as what was asked for. Cubase-free.
#pragma once
#include <functional>
#include <optional>
#include <string>

#include "cunductor/parameter.h"

namespace cunductor::host {

struct TextSource {
    std::function<std::string(double)> shown;                           // the text for a value, with its unit
    std::function<std::optional<double>(const std::string&)> convert;   // the plug-in's own conversion
    int steps = 0;                                                      // VST3 stepCount
};

TextValue findValue(const TextSource& source, const std::string& wanted);

// Same words, or same number and unit; a wanted text without a unit fits any. "1.2 kHz" is "1200 Hz".
bool sameText(const std::string& shown, const std::string& wanted);

} // namespace cunductor::host
