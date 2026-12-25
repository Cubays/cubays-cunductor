// The core service cubays.exp.audio, for the sources of this piece only. UI thread.
#pragma once
#include <cubays/service_audio.h>

#include "cunductor/song.h"

namespace cunductor::host {

extern const CuAudioApi* E;             // NULL = not on this build, see audioMissing()
Outcome audioOutcome(int status);

} // namespace cunductor::host
