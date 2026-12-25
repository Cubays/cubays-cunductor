// What the whole song has once, for the reading tools: tempo, time signatures, chords, the arranger.
#pragma once
#include "cunductor/json.h"
#include "cunductor/song.h"

namespace cunductor::requests {

// "time" of the project list: short, and in full what changes along the song as far as it is not very much.
Json timeResult(const host::Song& song);

} // namespace cunductor::requests
