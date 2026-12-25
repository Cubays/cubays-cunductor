// Adding, changing and deleting markers, in an open edit. UI thread.
#pragma once
#include "cunductor/markers.h"
#include "cunductor/song.h"

namespace cunductor::host {

Outcome addMarker(Marker& marker);                              // with the number 0, or one that is taken, it gets the next free one
Outcome changeMarker(const Marker& now, const Marker& to);      // position and cycle markers stay what they are
Outcome deleteMarker(const Marker& now);

} // namespace cunductor::host
