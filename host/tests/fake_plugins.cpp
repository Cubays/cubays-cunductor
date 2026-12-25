#include <cubays/service_plugins.h>

#include <cmath>
#include <cstdlib>
#include <cstring>

#include "cunductor/modulation.h"
#include "cunductor/strip.h"
#include "fake_state.h"

namespace cunductor::host {
namespace {

// An instrument or insert with one parameter, or something of the channel strip with many.
FakeCubase::Device* device(CuDeviceId id) { return deviceOf(id); }
const FakeCubase::Param* many(const FakeCubase::Device& d, uint32_t param)
{
    for (const auto& p : d.params)
        if (p.id == param) return &p;
    return nullptr;
}
int withParam(CuDeviceId id, uint32_t param)
{
    const auto* d = device(id);
    return !d ? CU_PPARAM_GONE : (d->params.empty() ? param == FakeCubase::kParam : many(*d, param) != nullptr) ? CU_PPARAM_OK : CU_PPARAM_NO_PARAM;
}

CuDeviceId instrumentOfTrack(CuTrack t)
{
    const auto* track = F->track(of(t));
    for (const auto& d : F->devices)
        if (track && d.channel == track->channel && d.slot < 0) return d.id;
    return 0;
}
CuTrack trackOfDevice(CuDeviceId id)
{
    const auto* d = device(id);
    for (const auto& t : F->listed)
        if (d && t.channel == d->channel) return handle(t.handle);
    return nullptr;
}
int paramInfo(CuDeviceId id, int index, CuPluginParamDesc* out)
{
    const auto* d = device(id);
    if (d && !d->params.empty()) return paramAt(*d, index, out);
    if (!d || index) return d ? CU_PPARAM_NO_PARAM : CU_PPARAM_GONE;
    out->id = FakeCubase::kParam;
    snprintf(out->titleUtf8, sizeof out->titleUtf8, "%s", d->param.c_str());
    return CU_PPARAM_OK;
}
int paramGet(CuDeviceId id, uint32_t param, double* out)
{
    const int s = withParam(id, param);
    if (s == CU_PPARAM_OK) *out = valueOf(*device(id), param) + (isMoved(CU_MODULATION_PARAMETER, id, param) ? 0.07 : 0);
    return s;
}
int paramFromText(CuDeviceId id, uint32_t param, const char* text, double* out)
{
    const int s = withParam(id, param);
    if (s == CU_PPARAM_OK && !device(id)->params.empty()) return CU_PPARAM_UNKNOWN;
    if (s == CU_PPARAM_OK) *out = std::atof(text) / 100;
    return s;
}

const FakeCubase::Installed* kindOf(const FakeCubase::Device& d)
{
    const auto i = std::find_if(F->installed.begin(), F->installed.end(), [&](const auto& x) { return x.identity == d.identity; });
    return i == F->installed.end() ? nullptr : &*i;
}

int statePrint(CuDeviceId id, size_t, CuPluginPrint* out)
{
    auto* d = device(id);
    if (!d) return CU_PSTATE_NO_DEVICE;
    if (d->silent) return CU_PSTATE_FAILED;
    ++F->valuesAsked;
    ++d->prints;
    out->readMs = d->readMs;
    snprintf(out->presetNameUtf8, sizeof out->presetNameUtf8, "%s", d->preset.c_str());
    return CU_PSTATE_OK;
}

int readState(CuDeviceId id, size_t, CuPluginStateSinkFn sink, void* user, CuPluginStateMeta*)
{
    const auto* d = device(id);
    if (!d) return CU_PSTATE_NO_DEVICE;
    if (d->silent) return CU_PSTATE_FAILED;
    CuPluginStateView v{ sizeof v };
    v.hasPresetName = 1;
    v.presetNameUtf8 = d->preset.c_str();
    const std::string state = stateOf(*d);
    v.compData = state.data();
    v.compSize = state.size();
    v.ctrlData = &d->value;
    v.ctrlSize = sizeof d->value;
    snprintf(v.classId, sizeof v.classId, "%s", d->identity.c_str());
    return sink(user, &v) ? CU_PSTATE_REJECTED : CU_PSTATE_OK;
}

} // namespace

int takeState(FakeCubase::Device& d, const CuPluginStateView& v)
{
    using T = FakeCubase::Installed::Takes;
    if (v.classId[0] && d.identity != v.classId) return CU_PSTATE_MISMATCH;
    const auto* kind = kindOf(d);
    const T takes = kind ? kind->takes : T::All;
    if (takes == T::Nothing) return CU_PSTATE_OK;       // as real ones do: they say nothing
    if (takes == T::Fails) return CU_PSTATE_FAULT;
    d.state.assign((const char*)v.compData, v.compSize);
    takeValues(d, d.state);
    if (v.ctrlSize == sizeof d.value) memcpy(&d.value, v.ctrlData, v.ctrlSize);
    if (takes == T::OwnWay) d.state += '.';
    if (kind && kind->converts) kind->converts(d.state);
    d.preset = v.presetNameUtf8 ? v.presetNameUtf8 : "";
    return CU_PSTATE_OK;
}

namespace {

int writeState(CuDeviceId id, const CuPluginStateView* v, CuPluginParamFn, void*, double*)
{
    auto* d = device(id);
    return d ? takeState(*d, *v) : CU_PSTATE_NO_DEVICE;
}

} // namespace

void fakePlugins(CuPluginsApi& p)
{
    p = { CU_PLUGINS_API_VERSION, sizeof p };
    p.exists = [](CuDeviceId id) { return device(id) ? 1 : 0; };
    p.describe = [](CuDeviceId id, CuPluginDeviceInfo* out) {
        const auto* d = device(id);
        if (!d) return 0;
        out->kind = d->slot < 0 ? CU_PDEV_TRACK_INSTRUMENT : d->slot == kEqSlot ? CU_PDEV_CHANNEL_EQ : d->slot == kPreSlot ? CU_PDEV_CHANNEL_PRE : isModulatorSlot(d->slot) ? CU_PDEV_MODULATOR : d->slot >= kGateSlot ? CU_PDEV_CHANNEL_STRIP : CU_PDEV_INSERT;
        return 1;
    };
    p.readState = readState;
    p.writeState = writeState;
    p.statePrint = statePrint;
    p.list = [](uint32_t, CuPluginListEntry*, size_t) -> size_t { return 0; };
    p.deviceIdOfInsert = [](CuInsert i) { return (CuDeviceId)(uintptr_t)i; };
    p.instrumentOfTrack = instrumentOfTrack;
    p.trackOfDevice = trackOfDevice;
    p.deviceName = [](CuDeviceId id, char* buf, int cap) -> int { return device(id) ? copy(device(id)->name, buf, cap) : CU_PPARAM_GONE; };
    p.paramCount = [](CuDeviceId id) -> int { return !device(id) ? (int)CU_PPARAM_GONE : device(id)->params.empty() ? 1 : (int)device(id)->params.size(); };
    p.paramInfo = paramInfo;
    p.paramGeneration = [](CuDeviceId id) -> int { return device(id) ? device(id)->generation : CU_PPARAM_GONE; };
    p.paramGet = paramGet;
    p.paramToText = [](CuDeviceId id, uint32_t param, double v, char* buf, int cap) -> int {
        const int s = withParam(id, param);
        if (s == CU_PPARAM_OK && many(*device(id), param)) return copy(many(*device(id), param)->text(v), buf, cap);
        return s == CU_PPARAM_OK ? copy(std::to_string((int)std::lround(v * 100)) + " %", buf, cap) : s;
    };
    p.paramFromText = paramFromText;
    p.paramModulated = [](CuDeviceId id, uint32_t param, double*) { return device(id) ? (int)isMoved(CU_MODULATION_PARAMETER, id, param) : -1; };
    p.automationState = [](CuDeviceId id, CuPluginAutomation* a) -> int {
        const auto* d = device(id);
        if (!d) return CU_PPARAM_GONE;
        a->readEnabled = d->reads;
        a->writeEnabled = d->writes;
        return CU_PPARAM_OK;
    };
    fakeEdits(p);
    p.paramHostValue = paramGet;
}

} // namespace cunductor::host
