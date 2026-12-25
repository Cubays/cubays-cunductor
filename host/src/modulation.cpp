// The only file that calls the core service cubays.exp.modulation.
#include "cunductor/modulation.h"

#include <cubays/service_modulation.h>

#include <algorithm>

#include "cunductor/own_change.h"
#include "cunductor/texts.h"
#include "chain_api.h"
#include "core_target.h"
#include "internal.h"
#include "plugins_api.h"
#include "watched.h"

namespace cunductor::host {
namespace {

static_assert(kModulatorSlot == CU_CHAIN_MODULATOR_SLOT);

const CuModulationApi* O = nullptr;
std::string g_missing = "Cunductor has not started";

using Kind = ModulatedValue::Kind;

const std::pair<Kind, int32_t> kKinds[] = { { Kind::Parameter, CU_MODULATION_PARAMETER }, { Kind::Volume, CU_MODULATION_VOLUME }, { Kind::Pan, CU_MODULATION_PAN },
                                            { Kind::SendLevel, CU_MODULATION_SEND_LEVEL }, { Kind::Other, CU_MODULATION_OTHER } };

ChainWritten written(int status)
{
    using How = ChainWritten::How;
    switch (status) {
    case CU_MODULATION_EXISTS: return { How::Refused, say("the modulator moves this value already") };
    case CU_MODULATION_NONE: return { How::Refused, say("the modulator does not move this value") };
    case CU_MODULATION_OTHER_TRACK: return { How::Refused, say("the modulator is on another track") };
    case CU_MODULATION_NOT_POSSIBLE: return { How::Refused, say("Cubase does not let this value be modulated") };
    case CU_CHAIN_GONE: return { How::Refused, say("the plug-in is not there any more") };
    default: return chainWritten(status);
    }
}

using Write = int (*)(const CuHost*, const CuModulation*, uint32_t, CuChainResult*);
ChainWritten write(Write CuModulationApi::*call, const Modulation& m, bool tryOnly)
{
    if (!O) return { ChainWritten::How::Refused, g_missing };
    const CuModulation want{ plugins::standing(m.modulator), m.output, m.bothWays ? CU_MOD_BIPOLAR : CU_MOD_UNIPOLAR, coreTarget(m.moves), m.depth, m.on, 0 };
    std::optional<OwnChange> change;
    if (!tryOnly) change.emplace(Own{ .what = Own::What::Slot, .channel = channelOf((uint64_t)(uintptr_t)plugins::trackOf(m.modulator)), .device = m.modulator });
    return written((O->*call)(H, &want, tryOnly ? CU_CHAIN_CHECK_ONLY : 0, nullptr));
}

} // namespace

CuModulationTarget coreTarget(const ModulatedValue& v)
{
    const auto k = std::find_if(std::begin(kKinds), std::end(kKinds), [&](const auto& x) { return x.first == v.kind; });
    return { v.kind == Kind::Parameter ? plugins::standing(v.device) : v.device, k->second, v.number };
}
ModulatedValue knownTarget(const CuModulationTarget& t)
{
    const auto k = std::find_if(std::begin(kKinds), std::end(kKinds), [&](const auto& x) { return x.second == t.kind; });
    const Kind kind = k == std::end(kKinds) ? Kind::Other : k->first;
    return { kind, kind == Kind::Parameter ? plugins::known(t.device) : t.device, t.number };
}

void startModulation(const CuHost* h)
{
    O = cuGetModulationApi(h);
    g_missing.clear();
    if (!O || !C || !CU_SVC_HAS_FN(CuChainApi, C, modulatorSlots)) O = nullptr, g_missing = "this Cubays core cannot reach the modulators";
#define NEED(fn) \
    if (O && !CU_SVC_HAS_FN(CuModulationApi, O, fn)) { O = nullptr; g_missing = "the modulators of this Cubays core have no " #fn; }
    NEED(list)
    NEED(connect)
    NEED(set)
    NEED(cut)
    NEED(rootValue)
#undef NEED
}

std::string modulatorsMissing() { return g_missing; }

int modulatorSlots(uint64_t channel) { return O && channel ? std::max(C->modulatorSlots(channel), 0) : 0; }

std::vector<InstalledPlugin> modulatorKinds() { return O ? pluginsOf("", CU_CHAIN_MODULATOR) : std::vector<InstalledPlugin>(); }

std::vector<std::string> modulatorNames(uint64_t channel)
{
    std::vector<std::string> all;
    for (int i = 0, n = modulatorSlots(channel); i < n; ++i)
        if (const std::optional<Slot> s = readSlot(channel, kModulatorSlot + i); s && s->device) all.push_back(s->name);
    return all;
}

std::vector<Modulation> modulationsOf(uint64_t modulator)
{
    const CuDeviceId id = plugins::standing(modulator);
    const int n = O && modulator ? O->list(id, nullptr, 0) : 0;
    if (n <= 0) return {};
    std::vector<CuModulation> all((size_t)n);
    all.resize((size_t)std::clamp(O->list(id, all.data(), n), 0, n));
    std::vector<Modulation> out;
    for (const CuModulation& m : all) out.push_back({ modulator, m.output, knownTarget(m.target), m.depth, m.polarity == CU_MOD_BIPOLAR, m.on != 0 });
    return out;
}

std::vector<Modulation> modulationsOn(uint64_t channel)
{
    std::vector<Modulation> all;
    for (int i = 0, n = modulatorSlots(channel); i < n; ++i)
        if (const std::optional<Slot> s = readSlot(channel, kModulatorSlot + i); s && s->device)
            for (const Modulation& m : modulationsOf(s->device)) all.push_back(m);
    return all;
}

ChainWritten connectModulation(const Modulation& want, bool tryOnly) { return write(&CuModulationApi::connect, want, tryOnly); }
ChainWritten setModulation(const Modulation& want, bool tryOnly) { return write(&CuModulationApi::set, want, tryOnly); }
ChainWritten cutModulation(const Modulation& which, bool tryOnly) { return write(&CuModulationApi::cut, which, tryOnly); }

std::optional<double> ownSetting(const ModulatedValue& value)
{
    double v = 0;
    const CuModulationTarget t = coreTarget(value);
    return O && t.device && O->rootValue(&t, &v) == 1 ? std::optional(v) : std::nullopt;
}

void showModulators(uint64_t track)
{
    const Watched watched((CuTrack)(uintptr_t)track);
    if (track && CU_HOST_HAS_FN(H, modulatorsOpenWindow)) H->modulatorsOpenWindow((CuTrack)(uintptr_t)track);
}

} // namespace cunductor::host
