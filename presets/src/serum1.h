// Serum 1: an .fxp file and its state hold the same chunk, two zlib streams and the length of the first one (little-endian).
#pragma once
#include <optional>

#include "bytes.h"
#include "content.h"

namespace cunductor::presets::serum1 {

// "VST" "Xfs" "X": the VST3 version, and the VST 2 version in Cubase, which appends the name of its DLL.
bool isClassId(std::string_view classId);

std::optional<Preset> parse(Bytes file, const std::string& stem, Why* why);             // .fxp
std::optional<Preset> parseState(Bytes component, const std::string& stem, Why* why);   // out of a .vstpreset

// Name and author from the start of an .fxp file (kHead bytes). Empty = another plug-in's file, or none.
struct Header { std::string name, author; bool read = false; };
constexpr size_t kHead = 32 * 1024;
std::optional<Header> parseHeader(Bytes start);

std::optional<State> build(const SerumSound& sound, const State& current, const std::string& name, Why* why);
Comparison compare(const State& meant, const State& readBack);

} // namespace cunductor::presets::serum1
