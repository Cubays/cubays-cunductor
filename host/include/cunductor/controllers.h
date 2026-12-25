// The controllers of MIDI parts: CC, pitch bend, aftertouch. UI thread. The changes only within an edit, see song.h.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "cunductor/curve.h"
#include "cunductor/song.h"

namespace cunductor::host {

// CuArrController.kind
enum class ControllerKind { Cc = 1, PitchBend = 2, Aftertouch = 3, PolyPressure = 4, Program = 5 };

struct Controller {
    CurvePoint point;           // `value` is the exact one, also between two MIDI steps
    ControllerKind kind = ControllerKind::Cc;
    int number = 0;             // of a CC and of poly pressure, else 0
    int channel = 0;            // from 0
};

std::string controllersMissing();                   // "" = they can be read and written here, else why not
// All of a part, also those outside its borders, from the left.
std::vector<Controller> controllersOf(uint64_t part);
// Takes away what the part has of that controller from `from` to before `to`, then writes `events`.
Outcome replaceControllers(uint64_t part, ControllerKind kind, int number, int channel, double from, double to, const std::vector<Controller>& events);

} // namespace cunductor::host
