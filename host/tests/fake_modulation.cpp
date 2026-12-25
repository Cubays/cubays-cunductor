#include <cubays/service_modulation.h>

#include <cmath>

#include "cunductor/modulation.h"
#include "cunductor/strip.h"
#include "fake_state.h"

namespace cunductor::host {
namespace {

using Moves = FakeCubase::Moves;

constexpr int kNoteTurns = 50;              // about the three seconds of the real one

Moves* made(const CuModulation& m)
{
    const auto it = std::find_if(F->modulated.begin(), F->modulated.end(), [&](const Moves& x) { return x.modulator == m.modulator && x.kind == m.target.kind && x.device == m.target.device && x.number == m.target.number; });
    return it == F->modulated.end() ? nullptr : &*it;
}

enum class Act { Connect, Set, Cut };
int write(Act act, const CuModulation* want, uint32_t flags)
{
    const auto* modulator = deviceOf(want->modulator);
    if (!modulator || !isModulatorSlot(modulator->slot)) return CU_CHAIN_GONE;
    const bool channel = want->target.kind != CU_MODULATION_PARAMETER;
    const auto* plug = channel ? nullptr : deviceOf(want->target.device);
    if (!channel && !plug) return CU_CHAIN_GONE;
    if ((channel ? want->target.device : plug->channel) != modulator->channel) return CU_MODULATION_OTHER_TRACK;
    if (plug == modulator) return CU_MODULATION_NOT_POSSIBLE;
    Moves* old = made(*want);
    if (act == Act::Connect ? old != nullptr : !old) return act == Act::Connect ? CU_MODULATION_EXISTS : CU_MODULATION_NONE;
    if (F->popup) return --F->popup, CU_CHAIN_BUSY;
    if (F->noting) return CU_CHAIN_BUSY;
    if (flags & CU_CHAIN_CHECK_ONLY) return CU_CHAIN_OK;
    if (act == Act::Cut) F->modulated.erase(F->modulated.begin() + (old - F->modulated.data()));
    else {
        const Moves now{ want->modulator, want->target.kind, want->target.device, want->target.number, want->depth, want->polarity == CU_MOD_BIPOLAR, want->on != 0 };
        old ? (void)(*old = now) : F->modulated.push_back(now);
    }
    F->noting = kNoteTurns;
    F->notingSlot = true;
    return CU_CHAIN_OK;
}

} // namespace

bool isMoved(int kind, uint64_t device, uint32_t number)
{
    return std::any_of(F->modulated.begin(), F->modulated.end(), [&](const Moves& m) { return m.kind == kind && m.device == device && m.number == number && m.on; });
}

uint32_t modulationFlags(uint64_t device)
{
    uint32_t flags = 0;
    for (const Moves& m : F->modulated) flags |= (m.modulator == device ? CU_CHAIN_SLOT_MODULATES : 0u) | (m.device == device ? CU_CHAIN_SLOT_MODULATED : 0u);
    return flags;
}

void fakeModulation(CuModulationApi& m)
{
    m = { CU_MODULATION_API_VERSION, sizeof m };
    m.outputCount = [](CuDeviceId) { return 1; };
    m.list = [](CuDeviceId modulator, CuModulation* out, int cap) {
        int n = 0;
        for (const Moves& x : F->modulated)
            if (x.modulator == modulator && ++n <= cap && out) out[n - 1] = { modulator, 0, x.bothWays ? CU_MOD_BIPOLAR : CU_MOD_UNIPOLAR, { x.device, x.kind, x.number }, x.depth, x.on, 0 };
        return n;
    };
    m.connect = [](const CuHost*, const CuModulation* want, uint32_t flags, CuChainResult*) { return write(Act::Connect, want, flags); };
    m.set = [](const CuHost*, const CuModulation* want, uint32_t flags, CuChainResult*) { return write(Act::Set, want, flags); };
    m.cut = [](const CuHost*, const CuModulation* want, uint32_t flags, CuChainResult*) { return write(Act::Cut, want, flags); };
    m.rootValue = [](const CuModulationTarget* t, double* out) {
        if (!isMoved(t->kind, t->device, t->number)) return 0;
        const FakeCubase::Channel& c = F->channels[t->kind == CU_MODULATION_PARAMETER ? 0 : t->device];
        if (t->kind == CU_MODULATION_PARAMETER) *out = valueOf(*deviceOf(t->device), t->number);
        else *out = t->kind == CU_MODULATION_VOLUME ? c.volume : t->kind == CU_MODULATION_PAN ? c.pan : c.sends[t->number].level;
        return 1;
    };
}

} // namespace cunductor::host
