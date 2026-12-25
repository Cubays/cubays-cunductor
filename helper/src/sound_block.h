// A sound as an MCP audio block, in a size that suits a model.
#pragma once
#include "cunductor/json.h"
#include "cunductor/measure.h"

namespace cunductor::helper {

constexpr double kMostSeconds = 60;     // of a block; what comes after is left out

// Mono, 24 kHz, 16 bit: about 64 KB of text a second. A model hears nothing above 13 kHz, and how wide it is stands in the numbers.
Json soundBlock(const measure::View& v);
Json textBlock(std::string text);

} // namespace cunductor::helper
