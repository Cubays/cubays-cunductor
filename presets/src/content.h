// What a checked preset holds, and how the parts of the piece refuse a file.
#pragma once
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "bytes.h"
#include "cunductor/json.h"
#include "cunductor/preset.h"

namespace cunductor::presets {

struct VitalSound { Json document; };               // the preset's JSON, always with a name
struct SerumSound { std::vector<uint8_t> chunk; };  // Serum 1's own chunk
struct PlainState { std::vector<uint8_t> component, controller; };  // as the plug-in wrote it

struct Content {
    std::variant<VitalSound, SerumSound, PlainState> sound;
};

constexpr size_t kMaxFile = 64u << 20;      // the largest seen is 27.5 MB
constexpr size_t kMaxState = 64u << 20;     // the same limit callers give the core's readState

// Fills `why` and is an empty value of whatever is returned: return refuse(why, Refusal::Broken, "it is cut off");
inline std::nullopt_t refuse(Why* why, Refusal refusal, const std::string& reason)
{
    if (why) *why = { refusal, (refusal == Refusal::PluginState ? "the preset cannot be put into the plug-in, because "
                                                                : "this file cannot be used, because ") + reason };
    return std::nullopt;
}

} // namespace cunductor::presets
