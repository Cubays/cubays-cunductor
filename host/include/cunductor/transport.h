// Playing, the cursor, the locators and the cycle. None of it is a change of the project. UI thread. Places are quarter notes
// from the start of the project.
#pragma once
#include <optional>

#include "cunductor/song.h"
#include "cunductor/song_service.h"

namespace cunductor::host {

struct Transport {
    bool playing = false, recording = false, cycle = false;
    double ppq = 0, seconds = 0;    // the cursor
    double left = 0, right = 0;     // the locators, left after right where he has turned them round
};
std::optional<Transport> readTransport();

// Cubase begins and stops a moment after the call. All are refused while it records.
Outcome startPlaying();
Outcome stopPlaying();
Outcome locate(double ppq);
Outcome setLocators(double left, double right);
Outcome setCycle(bool on);

// Calls fn on the UI thread in about ms. A timer of its own, beside callLater: a later call replaces the one before.
void watchLater(int ms, void (*fn)());

} // namespace cunductor::host
