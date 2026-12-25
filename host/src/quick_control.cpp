// The only file that calls the core service cubays.exp.quick_controls.
#include "cunductor/quick_control.h"

#include <cubays/service_quick_controls.h>

#include <algorithm>

#include "cunductor/texts.h"
#include "chain_api.h"
#include "core_target.h"
#include "internal.h"
#include "plugins_api.h"

namespace cunductor::host {
namespace {

const CuQuickControlsApi* Q = nullptr;
std::string g_missing = "Cunductor has not started";

ChainWritten written(int status)
{
    using How = ChainWritten::How;
    switch (status) {
    case CU_MODULATION_OTHER_TRACK: return { How::Refused, say("it is on another track") };
    case CU_MODULATION_NOT_POSSIBLE: return { How::Refused, say("a Quick Control cannot point to it") };
    case CU_CHAIN_GONE: return { How::Refused, say("the plug-in is not there any more") };
    default: return chainWritten(status);
    }
}

} // namespace

void startQuickControls(const CuHost* h)
{
    Q = cuGetQuickControlsApi(h);
    g_missing.clear();
    if (!Q) g_missing = "this Cubays core cannot reach the Quick Controls";
#define NEED(fn) \
    if (Q && !CU_SVC_HAS_FN(CuQuickControlsApi, Q, fn)) { Q = nullptr; g_missing = "the Quick Controls of this Cubays core have no " #fn; }
    NEED(list)
    NEED(point)
    NEED(learnStart)
    NEED(learnPoll)
    NEED(learnStop)
#undef NEED
}

std::string quickControlsMissing() { return g_missing; }

std::vector<QuickControl> quickControlsOf(uint64_t device)
{
    std::vector<CuQuickControl> all(CU_QC_SLOTS);
    all.resize((size_t)std::clamp(Q && device ? Q->list(plugins::standing(device), all.data(), CU_QC_SLOTS) : 0, 0, (int)CU_QC_SLOTS));
    std::vector<QuickControl> out;
    for (const CuQuickControl& c : all) out.push_back({ c.target.kind ? std::optional(knownTarget(c.target)) : std::nullopt, c.nameUtf8, c.valueUtf8 });
    return out;
}

ChainWritten pointQuickControl(uint64_t device, int number, const std::optional<ModulatedValue>& to, bool tryOnly)
{
    if (!Q) return { ChainWritten::How::Refused, g_missing };
    const CuModulationTarget target = to ? coreTarget(*to) : CuModulationTarget{};
    return written(Q->point(H, plugins::standing(device), number, to ? &target : nullptr, tryOnly ? CU_CHAIN_CHECK_ONLY : 0));
}

bool hear(uint64_t plugin) { return Q && Q->learnStart(H, plugins::standing(plugin)) == CU_CHAIN_OK; }
void unhear(uint64_t plugin) { if (Q) Q->learnStop(H, plugins::standing(plugin)); }

Heard heard(uint64_t plugin)
{
    Taken t;
    const int r = Q ? Q->learnPoll(H, plugins::standing(plugin), &t.param, &t.before) : CU_QUICK_CONTROL_NO_LEARN;
    return { r < 0, r == 1 ? std::optional(t) : std::nullopt };
}

} // namespace cunductor::host
