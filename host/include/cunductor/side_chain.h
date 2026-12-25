// The side-chain of a plug-in in a slot: its inputs, its switch and what goes into it. UI thread.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/routing.h"

namespace cunductor::host {

std::string sideChainMissing();             // "" = it can be read and set here, else why not

struct SideChain {
    bool on = false;                        // Cubase offers the inputs to other channels only then
    std::vector<Destination> inputs;        // as writeSend() of another channel takes them
};
std::optional<SideChain> readSideChain(uint64_t channel, int slot);         // none = the plug-in has none

struct SideChainSource {
    uint64_t channel = 0;
    int send = 0;                           // from 0; -1 = its output, below that its direct routing, which cannot be set from here
    int input = 0;                          // which of SideChain::inputs
    bool on = true;
};
std::vector<SideChainSource> sideChainSources(uint64_t channel, int slot);

// Switched off, the sends that go into it go on pointing at it: they are taken away before.
ChainWritten switchSideChain(uint64_t channel, int slot, uint64_t device, bool on, bool tryOnly = false);

} // namespace cunductor::host
