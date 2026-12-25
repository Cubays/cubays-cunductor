// Unpacks one zlib stream, bounded.
#pragma once
#include <cstdint>
#include <vector>

#include "bytes.h"

namespace cunductor::presets {

enum class Unpacked { Whole, CutOff, Broken, TooBig };

struct Stream {
    size_t packed = 0;              // bytes it took from the input
    uint64_t size = 0, hash = 0;    // of all its unpacked bytes
    std::vector<uint8_t> bytes;     // the first `keep` of them
};
// CutOff = the input ends before the stream does; `out` then holds what came until there.
Unpacked unpack(Bytes input, uint64_t maxSize, size_t keep, Stream& out);

} // namespace cunductor::presets
