// Bars put into the song, taken out of it and copied, with all that lies in them. UI thread. Only within an edit, see song.h.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "cunductor/song.h"

namespace cunductor::host {

std::string barsMissing();          // "" = it can be done here, else why not

// Places in quarter notes. tracks: empty = the whole song with tempo, signatures, markers and chords, where a locked or frozen track
// stays as it is; else only these with their automation, and one that is locked refuses all of it.
Outcome insertTime(double at, double length, const std::vector<uint64_t>& tracks);
Outcome removeTime(double from, double to, const std::vector<uint64_t>& tracks);
// over: it lies on top of what is there, else that moves back.
Outcome copyTime(double from, double to, double at, bool over, const std::vector<uint64_t>& tracks);

} // namespace cunductor::host
