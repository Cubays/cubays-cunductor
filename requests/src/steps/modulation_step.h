// A modulator moves a value, moves it in another way, or does not move it any more.
#pragma once
#include "modulated_value.h"

namespace cunductor::requests {

struct ModulationChange {
    PlugRef modulator;
    Words label;                    // of it, "LFO (modulator 1)"
    ModulationTarget moves;
    std::optional<ModulationHow> old;    // as the client read it; none = it does not move this value
    std::optional<ModulationHow> wanted; // none = it does not any more
};
MadeStep modulationStep(ModulationChange change);

// "moves" of modulator.add: each of them a step of its own. none = `rest` has them.
std::optional<MadeStep> modulationsOfNew(const Json& moves, const PlugRef& modulator, TaskDraft& draft, std::vector<MadeStep>& rest);

} // namespace cunductor::requests
