// Compares two JSON values by content.
#pragma once
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "cunductor/json.h"

namespace cunductor::presets {

struct JsonMatch {
    size_t compared = 0, different = 0;     // single values; a missing or resized part counts as one
    std::vector<std::string> differences;   // the first few: "filter_1_cutoff: 60 expected, 72 found"
};

// Asked about two single values that differ, by their name ("sample.samples"): true = no difference that counts.
using Harmless = std::function<bool(const std::string& name, const Json& meant, const Json& found)>;

// Everything `meant` holds must be in `found`; what `found` holds besides is not looked at. Numbers may differ by rounding.
void matchJson(const Json& meant, const Json& found, const std::string& name, JsonMatch& out, const Harmless& harmless = {});

// Exactly the same, members in any order.
bool sameJson(const Json& a, const Json& b);

} // namespace cunductor::presets
