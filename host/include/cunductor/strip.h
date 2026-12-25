// The channel strip of a mixer channel, its EQ and its Pre section. Each has a slot number of its own for readSlot(), loadPlugin() and
// removePlugin(), see chain.h; the EQ and the Pre section are always there and are only set. UI thread.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/chain.h"

namespace cunductor::host {

std::string stripMissing();                 // "" = they can be read and set here, else why not

constexpr int kGateSlot = 0x100, kCompressorSlot = 0x101, kEqSlot = 0x102, kToolsSlot = 0x103, kSaturatorSlot = 0x104, kLimiterSlot = 0x105;
constexpr int kPreSlot = 0x110;             // before everything else

std::vector<int> stripPlaces(uint64_t channel);             // in the order the signal takes, the EQ too; empty = the channel has no strip
std::vector<InstalledPlugin> stripModules(int slot);        // what can be loaded there

std::optional<bool> slotBypassed(uint64_t channel, int slot);
ChainWritten bypassSlot(uint64_t channel, int slot, uint64_t device, bool on, bool tryOnly = false);

// What of it is heard.
struct StripInUse {
    bool eq = false, pre = false;
    std::vector<std::string> modules;
};
StripInUse stripInUse(uint64_t channel);

} // namespace cunductor::host
