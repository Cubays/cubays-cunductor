#include "cunductor/strip.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <span>

#include "cunductor/own_change.h"
#include "cunductor/parameter.h"
#include "chain_api.h"
#include "internal.h"
#include "plugins_api.h"

namespace cunductor::host {

static_assert(kGateSlot == CU_CHAIN_STRIP_GATE && kCompressorSlot == CU_CHAIN_STRIP_COMPRESSOR && kEqSlot == CU_CHAIN_STRIP_EQ && kToolsSlot == CU_CHAIN_STRIP_TOOLS &&
              kSaturatorSlot == CU_CHAIN_STRIP_SATURATOR && kLimiterSlot == CU_CHAIN_STRIP_LIMITER && kPreSlot == CU_CHAIN_PRE_SECTION);

std::string stripMissing()
{
    if (!C) return chainMissing();
    const bool there = CU_SVC_HAS_FN(CuChainApi, C, strip) && CU_SVC_HAS_FN(CuChainApi, C, stripModules) && CU_SVC_HAS_FN(CuChainApi, C, bypass) && CU_SVC_HAS_FN(CuChainApi, C, setBypass);
    return there && plugins::hasNames() ? "" : "this Cubays core cannot reach the EQ and the channel strip";
}

std::vector<int> stripPlaces(uint64_t channel)
{
    const int n = channel && stripMissing().empty() ? C->strip(channel, nullptr, 0) : 0;
    if (n <= 0) return {};
    std::vector<int32_t> all((size_t)n);
    all.resize((size_t)std::clamp(C->strip(channel, all.data(), n), 0, n));
    return { all.begin(), all.end() };
}

std::vector<InstalledPlugin> stripModules(int slot)
{
    const int n = stripMissing().empty() ? C->stripModules(slot, nullptr, 0) : 0;
    if (n <= 0) return {};
    std::vector<CuChainPlugin> all((size_t)n);
    all.resize((size_t)std::clamp(C->stripModules(slot, all.data(), n), 0, n));
    std::vector<InstalledPlugin> out;
    for (const CuChainPlugin& p : all) out.push_back({ p.identity, p.nameUtf8, p.makerUtf8, p.categoryUtf8, false, (p.flags & CU_CHAIN_PLUGIN_IS_OFF) != 0 });
    return out;
}

std::optional<bool> slotBypassed(uint64_t channel, int slot)
{
    int32_t on = 0;
    if (!channel || !stripMissing().empty() || C->bypass(channel, slot, &on) != CU_CHAIN_OK) return std::nullopt;
    return on != 0;
}

ChainWritten bypassSlot(uint64_t channel, int slot, uint64_t device, bool on, bool tryOnly)
{
    if (const std::string why = stripMissing(); !why.empty()) return { ChainWritten::How::Refused, why };
    std::optional<OwnChange> change;
    if (!tryOnly) change.emplace(Own{ .what = Own::What::Slot, .channel = channel, .device = device });
    return chainWritten(C->setBypass(H, channel, slot, plugins::standing(device), on, tryOnly ? CU_CHAIN_CHECK_ONLY : 0, nullptr));
}

// The numbers of the parameters are the same in every channel. Asked once: this is read of every track of a project.
struct Watched {
    std::vector<uint32_t> eqOn, preOn;
    uint32_t gain = 0;
    double noGain = 0;
};
static const Watched* watched(uint64_t eq, uint64_t pre)
{
    static std::optional<Watched> all;
    if (all) return &*all;
    Watched w;
    const auto add = [](std::vector<uint32_t>& to, uint64_t device, std::initializer_list<const char*> names) {
        for (const char* name : names)
            if (const std::optional<uint32_t> param = parameterCalled(device, name)) to.push_back(*param);
        return to.size() == names.size();
    };
    const std::optional<uint32_t> gain = parameterCalled(pre, "inputGain");
    const std::optional<double> none = gain ? plugins::fromPlain(pre, *gain, 0) : std::nullopt;
    if (!none || !add(w.eqOn, eq, { "band1:on", "band2:on", "band3:on", "band4:on" }) || !add(w.preOn, pre, { "lowCutOn", "highCutOn", "inputPhase" })) return nullptr;
    w.gain = *gain;
    w.noGain = *none;
    return &all.emplace(std::move(w));
}

StripInUse stripInUse(uint64_t channel)
{
    StripInUse used;
    if (!channel || !stripMissing().empty()) return used;
    int32_t places[16];
    const int n = std::min(C->strip(channel, places, (int)std::size(places)), (int)std::size(places));
    if (n <= 0) return used;
    const auto sounds = [&](int slot) { return !slotBypassed(channel, slot).value_or(false); };
    for (const int32_t slot : std::span(places, (size_t)n))
        if (const std::optional<Slot> s = slot == kEqSlot ? std::nullopt : readSlot(channel, slot); s && s->device && s->on && sounds(slot)) used.modules.push_back(s->name);
    const std::optional<Slot> eq = readSlot(channel, kEqSlot), pre = readSlot(channel, kPreSlot);
    const Watched* w = eq && eq->device && pre && pre->device ? watched(eq->device, pre->device) : nullptr;
    if (!w) return used;
    const auto anyOn = [](uint64_t device, const std::vector<uint32_t>& params) {
        return std::any_of(params.begin(), params.end(), [&](uint32_t p) { return plugins::value(device, p).value_or(0) > 0.5; });
    };
    used.eq = anyOn(eq->device, w->eqOn) && sounds(kEqSlot);
    used.pre = (anyOn(pre->device, w->preOn) || std::fabs(plugins::value(pre->device, w->gain).value_or(w->noGain) - w->noGain) > 1e-4) && sounds(kPreSlot);
    return used;
}

} // namespace cunductor::host
