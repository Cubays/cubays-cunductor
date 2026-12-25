// How a port of a MIDI output list is named to him and to the client.
#pragma once
#include <string>

#include "cunductor/midi_out.h"

namespace cunductor::requests {

// Cubase's own "Not Connected" has no name of its own: the client writes it "none".
inline std::string portName(const host::MidiPort& port) { return port.id ? port.name : "none"; }

} // namespace cunductor::requests
