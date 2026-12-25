// The modulators of a track. Each is in a slot, for readSlot(), loadPlugin(), removePlugin(), bypassSlot() and the side-chain as an insert is,
// see chain.h; here is what each of them moves. UI thread.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/chain.h"

namespace cunductor::host {

std::string modulatorsMissing();            // "" = they can be read and set here, else why not

constexpr int kModulatorSlot = 0x200;       // the first of them
inline bool isModulatorSlot(int slot) { return slot >= kModulatorSlot; }
int modulatorSlots(uint64_t channel);       // how many; 0 = the channel has none
std::vector<InstalledPlugin> modulatorKinds();              // "LFO", "Envelope Follower" ..
std::vector<std::string> modulatorNames(uint64_t channel);  // of those it has

// Also what a Quick Control points to, see quick_control.h.
struct ModulatedValue {
    enum class Kind { Parameter, Volume, Pan, SendLevel, Other };
    Kind kind = Kind::Volume;
    uint64_t device = 0;                    // of Parameter: the plug-in; else the channel
    uint32_t number = 0;                    // ... the VST3 ParamID; of SendLevel: the send, from 0

    bool operator==(const ModulatedValue&) const = default;
};
struct Modulation {
    uint64_t modulator = 0;
    int output = 0;                         // every kind of Cubase 16 has one
    ModulatedValue moves;
    double depth = 0;                       // -1..1 of the whole range of the value
    bool bothWays = true;                   // around the value, else from it to one side
    bool on = true;

    bool operator==(const Modulation&) const = default;
};
std::vector<Modulation> modulationsOf(uint64_t modulator);
std::vector<Modulation> modulationsOn(uint64_t channel);    // of all its modulators

ChainWritten connectModulation(const Modulation& want, bool tryOnly = false);       // there is none of this output on this value yet
ChainWritten setModulation(const Modulation& want, bool tryOnly = false);           // there is one: depth, bothWays, on
ChainWritten cutModulation(const Modulation& which, bool tryOnly = false);

// What he has set for a value that a modulator moves now: a parameter 0..1, volume and send level in dB, pan as readMix() has it. None =
// nothing moves it, and it reads as he has set it.
std::optional<double> ownSetting(const ModulatedValue& value);

void showModulators(uint64_t track);        // Cubase's window of them

} // namespace cunductor::host
