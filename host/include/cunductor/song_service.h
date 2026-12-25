// Whether the core can play, set tempo and time signature, bring in audio files and render: see transport.h, tempo.h and
// song_jobs.h.
#pragma once
#include <string>

namespace cunductor::host {

std::string songMissing();          // "" = it can, else why not

} // namespace cunductor::host
