// The time signatures of the song. UI thread.
#pragma once
#include <vector>

#include "cunductor/song.h"

namespace cunductor::host {

std::vector<Signature> readSignatures();        // from the left; empty = they cannot be read

// In an open edit. The later ones keep their bar numbers.
Outcome setSignature(int bar, int beats, int unit);     // up to the next one
Outcome removeSignature(int bar);                       // the one that begins there; not the first of the project

} // namespace cunductor::host
