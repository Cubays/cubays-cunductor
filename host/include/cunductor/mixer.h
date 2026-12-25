// Volume, pan, mute and solo of mixer channels. UI thread. A channel's number is the core's, good while the channel is there.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/words.h"

namespace cunductor::host {

enum class MixValue { Volume, Pan, Mute, Solo };

std::string mixerMissing();                 // "" = the mixer can be read and set here, else why not

uint64_t channelOf(uint64_t track);         // 0 = none, or a track made in this UI turn
uint64_t someOutput();                      // an audio channel that is there when no track is; 0 = none
std::vector<uint64_t> outputs();            // every output channel
std::string channelName(uint64_t channel);
uint64_t trackOf(uint64_t channel);         // 0 = an output

struct MixState {
    double value = 0;                       // dB, -100..100, 0/1; on a MIDI channel MIDI numbers. Where a modulator moves it, what he has set
    double min = 0, max = 0;
    double place = 0;                       // 0..1, of the fader
    std::string text;                       // as Cubase shows it, with dB
    bool midi = false;
    bool mutedBySolo = false;               // value is his own mute, not what the button shows
};
enum class MixRead { Ok, Gone, NoValue, OtherPanner, Failed };
MixRead readMix(uint64_t channel, MixValue which, MixState& out);
// For many channels: without `midi`, and the text of a mute or solo is none.
MixRead readMixValue(uint64_t channel, MixValue which, MixState& out);

std::optional<double> mixFromText(uint64_t channel, MixValue which, const std::string& text);
std::string mixText(uint64_t channel, MixValue which, double value);
std::optional<double> mixPlace(uint64_t channel, MixValue which, double value);

bool soloIsOn(uint64_t channel);            // then a mute cannot be set
struct MixSwitches {
    bool mute = false;                      // his own, not that of a solo somewhere else
    bool solo = false;                      // also along with another channel
};
std::optional<MixSwitches> readSwitches(uint64_t channel);
bool leavesRow(uint64_t channel, MixValue which);   // in the MixConsole History; also when the channel has no such value

enum class Curve { None, Holds, Unknown };  // whether automation takes a new value back
struct MixAutomation {
    Curve curve = Curve::Unknown;
    bool write = false;
};
MixAutomation mixAutomation(uint64_t channel, MixValue which);
// What Cubase moves along right now: with a Link Group and Q-Link only without onlyThis, see writeMix.
std::vector<uint64_t> linkedTo(uint64_t channel, MixValue which);
// linkedTo() where they cannot stay (this one is a VCA fader, or its mute goes on to what is routed into it), else nobody.
std::vector<uint64_t> takesAlong(uint64_t channel, MixValue which);

enum class MixWrite { Done, OnlyWithOthers, Refused };
struct MixWritten {
    MixWrite how = MixWrite::Refused;       // Done proves nothing: read it back. Refused: nothing was written
    Words why;
};
// onlyThis: linked channels stay. OnlyWithOthers: that cannot be for this one (a VCA fader, a group's mute), nothing was written.
MixWritten writeMix(uint64_t channel, MixValue which, double value, bool onlyThis);

} // namespace cunductor::host
