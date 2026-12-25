// The container of .vstpreset files: a class id and a list of chunks ("Comp", "Cont", "Info", "Prog").
#pragma once
#include <optional>
#include <string>

#include "bytes.h"

namespace cunductor::presets {

struct Vst3Preset {
    std::string classId;
    std::optional<Bytes> component, controller;
    Bytes info;                 // XML, may be empty
    bool holdsProgram = false;  // a "Prog" chunk: a program for a program list, no state
};
// `error` is set when empty.
std::optional<Vst3Preset> findVst3Preset(Bytes file, std::string* error);

// Why no state of the plug-in can be had from it, NULL = there is one.
const char* noStateIn(const Vst3Preset& preset);

// The value of <Attribute id="..." value="..."> in the info chunk, "" = not there.
std::string infoValue(Bytes info, std::string_view id);

} // namespace cunductor::presets
