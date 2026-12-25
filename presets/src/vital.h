// Vital: presets are JSON, and so is the state, inside a VST 2 bank.
#pragma once
#include <optional>

#include "bytes.h"
#include "content.h"

namespace cunductor::presets::vital {

inline constexpr char kClassId[] = "56535456697461766974616C00000000";  // "VST" "Vita" "vital"

// The preset in a .vital file (`stem` = its name when it holds none) ...
std::optional<Preset> parse(Bytes file, const std::string& stem, Why* why);
// ... or in the state a .vstpreset holds.
std::optional<Preset> parseState(Bytes component, const std::string& stem, Why* why);

std::optional<State> build(const VitalSound& sound, const State& current, Why* why);
Comparison compare(const State& meant, const State& readBack);

} // namespace cunductor::presets::vital
