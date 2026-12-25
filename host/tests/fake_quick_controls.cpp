#include <cubays/service_quick_controls.h>

#include "fake_state.h"

namespace cunductor::host {
namespace {

int slotsOf(uint64_t device) { return deviceOf(device) || F->channels.contains(device) ? CU_QC_SLOTS : CU_CHAIN_GONE; }

int list(CuDeviceId device, CuQuickControl* out, int cap)
{
    const int n = slotsOf(device);
    for (int i = 0; i < n && i < cap && out; ++i) {
        out[i] = {};
        const auto q = F->quick.find({ device, i });
        if (q == F->quick.end()) continue;
        const FakeCubase::Moves& to = q->second;
        const auto* plug = to.kind == CU_MODULATION_PARAMETER ? deviceOf(to.device) : nullptr;
        out[i].target = { to.device, to.kind, to.number };
        copy(plug ? plug->param : "Volume", out[i].nameUtf8, sizeof out[i].nameUtf8);
        copy(plug ? "50 %" : "0.00", out[i].valueUtf8, sizeof out[i].valueUtf8);
    }
    return n;
}

int point(const CuHost*, CuDeviceId device, int32_t number, const CuModulationTarget* t, uint32_t flags)
{
    if (const int n = slotsOf(device); number < 0 || number >= n) return n < 0 ? n : CU_CHAIN_NO_SLOT;
    const auto* own = deviceOf(device);
    if (t) {
        const auto* plug = t->kind == CU_MODULATION_PARAMETER ? deviceOf(t->device) : nullptr;
        if (t->kind == CU_MODULATION_PARAMETER && !plug) return CU_CHAIN_GONE;
        if (own && plug != own) return CU_MODULATION_NOT_POSSIBLE;
        if (!own && (plug ? plug->channel : t->device) != device) return CU_MODULATION_OTHER_TRACK;
    }
    if (F->popup) return --F->popup, CU_CHAIN_BUSY;
    if (flags & CU_CHAIN_CHECK_ONLY) return CU_CHAIN_OK;
    if (t) F->quick[{ device, number }] = { 0, t->kind, t->device, t->number };
    else F->quick.erase({ device, number });
    return CU_CHAIN_OK;
}

} // namespace

void fakeQuickControls(CuQuickControlsApi& q)
{
    q = { CU_QUICK_CONTROLS_API_VERSION, sizeof q };
    q.list = list;
    q.point = point;
    q.learnStart = [](const CuHost*, CuDeviceId plugin) {
        const auto* d = deviceOf(plugin);
        return d ? F->hearing[plugin] = *d, (int)CU_CHAIN_OK : (int)CU_CHAIN_GONE;
    };
    q.learnPoll = [](const CuHost*, CuDeviceId plugin, uint32_t* param, double* before) {
        if (!deviceOf(plugin)) F->hearing.erase(plugin);
        if (!F->hearing.contains(plugin)) return (int)CU_QUICK_CONTROL_NO_LEARN;
        const auto t = std::find_if(F->touched.begin(), F->touched.end(), [&](const auto& x) { return x.first == plugin; });
        if (t == F->touched.end()) return 0;
        *param = t->second;
        *before = valueOf(F->hearing[plugin], t->second);
        F->touched.erase(t);
        return 1;
    };
    q.learnStop = [](const CuHost*, CuDeviceId plugin) { return F->hearing.erase(plugin), (int)CU_CHAIN_OK; };
}

} // namespace cunductor::host
