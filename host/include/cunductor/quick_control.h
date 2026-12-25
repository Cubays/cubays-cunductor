// What the Quick Controls of a track and of a plug-in point to, and which control of a plug-in he moves by hand. UI thread.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/modulation.h"

namespace cunductor::host {

std::string quickControlsMissing();         // "" = they can be read and set here, else why not

struct QuickControl {
    std::optional<ModulatedValue> to;       // none = it points to nothing; device 0 = Cubase does not say to what
    std::string name, text;                 // of it, as Cubase shows them
};
// Of a track by its channel, or of a plug-in. Empty = it has none.
std::vector<QuickControl> quickControlsOf(uint64_t device);
// number: from 0. to: none = to nothing. Cubase has no entry for it in either history.
ChainWritten pointQuickControl(uint64_t device, int number, const std::optional<ModulatedValue>& to, bool tryOnly = false);

// From hear() on until unhear(), also when he selects another track. It points no Quick Control anywhere.
bool hear(uint64_t plugin);                 // false = it has nothing that can be heard
void unhear(uint64_t plugin);
struct Taken {
    uint32_t param = 0;                     // VST3 ParamID
    double before = 0;                      // 0..1, when hear() was called
};
struct Heard {
    bool ended = false;                     // the plug-in or the project is gone
    std::optional<Taken> taken;             // since the last time
};
Heard heard(uint64_t plugin);

} // namespace cunductor::host
