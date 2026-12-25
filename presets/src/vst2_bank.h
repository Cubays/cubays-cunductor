// The VST 2 containers: a bank inside the state of a VST3 plug-in ("VstW" + "CcnK" ... "FBCh"), and .fxp files.
// Layouts: Steinberg's "Preset Format" page and vstfxstore.h; sizes are big-endian.
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "bytes.h"

namespace cunductor::presets {

constexpr uint32_t fourCc(const char (&id)[5])
{
    return (uint32_t)(uint8_t)id[0] << 24 | (uint32_t)(uint8_t)id[1] << 16 | (uint32_t)(uint8_t)id[2] << 8 | (uint8_t)id[3];
}

struct Bank {
    size_t start = 0;           // of "CcnK" in the state
    uint32_t pluginId = 0;
    Bytes chunk;                // what the plug-in stored
};
// Empty when the state has no such bank or its sizes do not fit.
std::optional<Bank> findBank(Bytes state);
// The same state with another chunk; both sizes are corrected, everything else stays.
std::vector<uint8_t> withChunk(Bytes state, const Bank& bank, Bytes chunk);

struct Program {                // an .fxp file with a chunk
    uint32_t pluginId = 0;
    Bytes name;                 // 28 bytes, ends at a zero
    Bytes chunk;                // as much of it as `file` holds
    bool whole = false;
};
std::optional<Program> findProgram(Bytes file);

} // namespace cunductor::presets
