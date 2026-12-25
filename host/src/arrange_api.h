// The core service cubays.exp.arrange, for the sources of this piece only. UI thread.
#pragma once
#include <cubays/service_arrange.h>

#include "cunductor/session_ids.h"
#include "cunductor/song.h"

namespace cunductor::host {

extern const CuArrangeApi* A;           // NULL = not on this build, see arrangeMissing()
extern SessionIds g_partIds;

void startArrange(const CuHost* h);
constexpr char kOlderCore[] = "this Cubays core is older than Cunductor and cannot do that";
Outcome outcome(int status);            // of an editing call
Outcome takenAway(int status);          // of one that deletes a track or undoes a row: Cubase must not have a text field open then

} // namespace cunductor::host
