// Where a MIDI track plays: a port of its output list and the MIDI channel. Cubase has neither in any of its histories. UI thread.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/chain.h"

namespace cunductor::host {

struct MidiPort {
    uint32_t id = 0;                // 0 = not connected. Good for this session: a port is found again by its name
    std::string name;               // as Cubase lists it, "" for "Not Connected"
};
bool samePort(const MidiPort& a, const MidiPort& b);
struct MidiOut {
    MidiPort port;
    int channel = 0;                // 1 to 16, 0 = any
};

std::string midiOutMissing();       // "" = MIDI outputs can be read and set here, else why not
// None = no MIDI track (an instrument track plays its own instrument), or Cubase does not say.
std::optional<MidiOut> readMidiOut(uint64_t track);
// What the list of the track offers now, in its order. None = it cannot be asked at the moment.
std::optional<std::vector<MidiPort>> midiPorts(uint64_t track);
// What is not given stays. Notes that sound there stop.
ChainWritten writeMidiOut(uint64_t track, const std::optional<MidiPort>& port, std::optional<int> channel, bool tryOnly);

} // namespace cunductor::host
