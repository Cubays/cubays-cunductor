// The core's song service, shared by the sources of this piece that use it.
#pragma once
#include <cubays/service_song.h>

#include "cunductor/song.h"

namespace cunductor::host {

extern const CuSongApi* S;          // NULL = see songMissing()
Outcome songOutcome(int status);    // `later` where it can be done once he has ended what is in the way

} // namespace cunductor::host
