// Serum 2 (.SerumPreset): "XferJson", a zero, the length of a JSON header (64 bit), the header, then the unpacked size, a version
// (32 bit each) and one zstd frame of CBOR.
//
// Only the header is read: listing works, loading does not. It needs a zstd decoder and a CBOR reader; then a sound of its own in
// content.h, and here parse, build and compare as for the others:
//  - state = the preset's tree without what only presets have, "default" spelled out, the running version and "component" added;
//  - the header's "hash" is the MD5 of the zstd frame;
//  - a second tree for the controller, or Serum 2 shows "Init";
//  - refuse unknown effect types and links to parts that are not there (they crash the host), and presets newer than the plug-in;
//  - an "Init" sound after the write means it was refused: Serum 2 does not report it.
#pragma once
#include <optional>
#include <string>

#include "bytes.h"

namespace cunductor::presets::serum2 {

inline constexpr char kClassId[] = "56534558667350736572756D20320000";  // "VSE" "XfsP" "serum 2"

struct Header { std::string name, author, tags, version; };
constexpr size_t kHead = 16 * 1024;
bool isFile(Bytes start);
std::optional<Header> parseHeader(Bytes start);

} // namespace cunductor::presets::serum2
