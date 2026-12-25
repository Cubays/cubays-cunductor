// The colours of the open project and of its tracks. UI thread.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/song.h"

namespace cunductor::host {

struct Color {
    int slot = -1;                  // in the project's palette, from 0; -1 = the track has none of its own
    Words name;
    uint32_t rgb = 0;
};
std::vector<Color> palette();       // empty = it cannot be read here

struct TrackColor : Color {
    bool mixed = false;             // not one of the palette: only Cubase's Undo brings it back
};
std::optional<TrackColor> colorOf(uint64_t track);

Outcome colorTrack(uint64_t track, int slot);       // only within an edit, see song.h

} // namespace cunductor::host
