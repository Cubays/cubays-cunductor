#include "cunductor/plugin_state.h"

#include "cunductor/own_change.h"
#include "cunductor/texts.h"
#include "arrange_api.h"
#include "internal.h"
#include "plugin_state_view.h"
#include "plugins_api.h"

namespace cunductor::host {

CuPluginStateView viewOf(const PluginState& s)
{
    CuPluginStateView v{ sizeof v };
    v.hasPresetName = s.named;
    v.presetNameUtf8 = s.named ? s.presetName.c_str() : nullptr;
    v.compData = s.component.data();
    v.compSize = s.component.size();
    v.ctrlData = s.controller.data();
    v.ctrlSize = s.controller.size();
    s.classId.copy(v.classId, sizeof v.classId - 1);
    return v;
}

std::string pluginId(uint64_t device) { return g_pluginIds.idFor(device); }
std::string pluginName(uint64_t device) { return plugins::name(device); }
std::vector<uint64_t> rackInstruments() { return plugins::rackInstruments(); }
uint64_t trackOfPlugin(uint64_t device) { return device ? (uint64_t)(uintptr_t)plugins::trackOf(device) : 0; }
bool pluginThere(uint64_t device) { return device && plugins::alive(device); }

KeptState readState(uint64_t device)
{
    auto kept = std::make_shared<PluginState>();
    return plugins::readState(device, *kept) ? kept : nullptr;
}

ChosenPreset readPreset(uint64_t device, size_t most)
{
    CuPluginPrint p{ sizeof p };
    const int status = plugins::statePrint(device, most, p);
    using S = ChosenPreset::Is;
    return { status == CU_PSTATE_OK ? S::Read : status == CU_PSTATE_TOO_BIG ? S::TooBig : S::NotGiven, p.presetNameUtf8, p.readMs };
}

Words writeState(uint64_t device, const PluginState& state)
{
    const OwnChange change({ .what = Own::What::Sound, .device = device });
    switch (const int status = plugins::writeState(device, viewOf(state))) {
    case CU_PSTATE_OK: return {};
    case CU_PSTATE_NO_DEVICE: return say("the plug-in is not there any more");
    case CU_PSTATE_FAULT: return say("the plug-in failed while it took the settings");
    default: return say("the plug-in did not take the settings ({0})", status);
    }
}

StateAutomation automationOf(uint64_t device)
{
    const std::optional<CuPluginAutomation> a = plugins::automation(device);
    CuArrProject p{ sizeof p };
    const bool plays = A && A->projectInfo(&p) == CU_ARR_OK && (p.flags & CU_ARR_PLAYING);
    return { plays && (!a || a->writeEnabled || a->writeActive), a && a->readEnabled };
}

} // namespace cunductor::host
