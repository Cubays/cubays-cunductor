// The whole settings of a plug-in: read as a copy, written back. UI thread.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "cunductor/words.h"

namespace cunductor::host {

struct PluginState {
    std::string classId;                    // 32 characters
    std::string presetName;                 // that Cubase shows
    bool named = false;                     // false = there is none to read
    std::vector<uint8_t> component, controller;
};
using KeptState = std::shared_ptr<const PluginState>;

std::string pluginId(uint64_t device);      // its short name, see session_ids.h
std::string pluginName(uint64_t device);
bool pluginThere(uint64_t device);
uint64_t trackOfPlugin(uint64_t device);        // 0 = a rack instrument without one, or it is gone

KeptState readState(uint64_t device);       // NULL = the plug-in does not give it
// The preset that is chosen, also in the plug-in's own window. Some keep its name in their settings, and writing those out takes
// one with many samples some hundred ms: one plug-in in a UI turn. That the settings are others says nothing about who changed
// them: Vital keeps the tempo in them, and Serum 2 where its effects are after every playback.
struct ChosenPreset {
    enum class Is { Read, TooBig, NotGiven } is = Is::NotGiven;
    std::string name;                       // "" = none is known
    double ms = 0;                          // so long the plug-in took
};
ChosenPreset readPreset(uint64_t device, size_t most);      // most: bytes
std::vector<uint64_t> rackInstruments();    // of the F11 rack

// "" = Cubase has passed it on; whether the plug-in took it shows only in readState.
Words writeState(uint64_t device, const PluginState& state);

// What automation does with settings that are written now.
struct StateAutomation {
    bool records = false;                   // Write is on while Cubase plays: every value that changes becomes a curve, which then holds
                                            // the next settings too. So wait until this is over
    bool follows = false;                   // Read is on: a value that has a curve goes back to it
};
StateAutomation automationOf(uint64_t device);

} // namespace cunductor::host
