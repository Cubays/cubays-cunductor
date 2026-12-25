// What was measured of a sound, in the numbers a musician works with.
#pragma once
#include "cunductor/audio_file.h"
#include "cunductor/json.h"
#include "cunductor/measure.h"

namespace cunductor::helper {

measure::View viewOf(const Sound& s);

// bars: the mod's [bar, seconds, beats] list, for the hits as [bar, beat]; without it there are none.
constexpr size_t kMostHits = 128;
Json measured(const Sound& s, const Json& bars, size_t mostHits = kMostHits);
// Adds a sound of the same rate to another, from the first sample on; a mono one to every channel. An empty `to` becomes it.
void addSound(Sound& to, const Sound& more);
// now against earlier: how much louder it is, and what is different once both are equally loud.
Json difference(const Sound& earlier, const Sound& now, const measure::Matched& matched);

} // namespace cunductor::helper
