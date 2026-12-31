#include "cunductor/sampler.h"

#include <cubays/service_sampler.h>

#include <algorithm>

#include "arrange_api.h"
#include "cunductor/own_change.h"
#include "cunductor/texts.h"
#include "internal.h"

namespace cunductor::host {
namespace {

const CuSamplerApi* P = nullptr;
std::string g_missing = "Cunductor has not started";

static_assert((int)SamplerControl::RootKey == CU_SAMPLER_ROOT_KEY && (int)SamplerControl::Fine == CU_SAMPLER_FINE && (int)SamplerControl::Start == CU_SAMPLER_START &&
              (int)SamplerControl::TriggerMode == CU_SAMPLER_PLAY_MODE && (int)SamplerControl::LoopMode == CU_SAMPLER_LOOP_MODE && (int)SamplerControl::LoopCrossfade == CU_SAMPLER_LOOP_CROSSFADE &&
              (int)SamplerControl::Gain == CU_SAMPLER_GAIN && (int)SamplerControl::Volume == CU_SAMPLER_VOLUME && (int)SamplerControl::Voices == CU_SAMPLER_VOICES &&
              (int)SamplerControl::EnvelopeMode == CU_SAMPLER_ENVELOPE_MODE && (int)SamplerControl::Filter == CU_SAMPLER_FILTER_ON && (int)SamplerControl::Cutoff == CU_SAMPLER_FILTER_CUTOFF &&
              (int)SamplerControl::KeyHigh == CU_SAMPLER_KEY_HIGH && (int)SamplerControl::KeyHigh < (int)SamplerControl::Attack);

CuTrack handle(uint64_t track) { return (CuTrack)(uintptr_t)track; }
bool ofEnvelope(SamplerControl c) { return c >= SamplerControl::Attack; }

std::optional<CuSamplerEnvelope> envelope(uint64_t track)
{
    CuSamplerEnvelope e{ sizeof e };
    return P && P->envelopeInfo(handle(track), &e) == CU_ARR_OK ? std::optional(e) : std::nullopt;
}
double& partOf(CuSamplerEnvelope& e, SamplerControl c)
{
    return c == SamplerControl::Attack ? e.attack : c == SamplerControl::Decay ? e.decay : c == SamplerControl::Sustain ? e.sustain : e.release;
}

Outcome samplerOutcome(int status)
{
    if (status == CU_SAMPLER_FILE_REFUSED) return { false, say("the Sampler Track does not take the file") };
    if (status == CU_SAMPLER_NOT_TAKEN) return { false, say("the Sampler Track did not take the sound in in time; another try can work"), false, true };
    if (status == CU_SAMPLER_NOT_HERE) return { false, say("the Sampler Track of this Cubase version does not have this control") };
    if (status == CU_SAMPLER_OTHER_STATE) return { false, say("the old sound cannot be brought back") };
    return outcome(status);
}

} // namespace

void startSampler(const CuHost* h)
{
    P = cuGetSamplerApi(h);
    g_missing = P ? "" : "the Cubays core cannot reach the Sampler Track in this Cubase version";
    if (P && !CU_SVC_HAS_FN(CuSamplerApi, P, settleMs)) P = nullptr, g_missing = kOlderCore;
}
void stopSampler() { P = nullptr; }

std::string samplerMissing() { return arrangeMissing().empty() ? g_missing : arrangeMissing(); }

std::optional<SamplerSound> samplerSound(uint64_t track)
{
    CuSamplerSound s{ sizeof s };
    if (!P || P->soundInfo(handle(track), &s) != CU_ARR_OK) return std::nullopt;
    return SamplerSound{ s.fileUtf8, (s.flags & CU_SAMPLER_MISSING) != 0, s.seconds };
}

std::optional<double> samplerValue(uint64_t track, SamplerControl control)
{
    if (ofEnvelope(control)) {
        std::optional<CuSamplerEnvelope> e = envelope(track);
        return e ? std::optional(partOf(*e, control) * (control == SamplerControl::Sustain ? 100 : 1000)) : std::nullopt;
    }
    CuSamplerValue v{ sizeof v };
    return P && P->controlInfo(handle(track), (int)control, &v) == CU_ARR_OK ? std::optional(v.value) : std::nullopt;
}

bool samplerEnvelopeDrawn(uint64_t track)
{
    const std::optional<CuSamplerEnvelope> e = envelope(track);
    return e && (e->flags & CU_SAMPLER_ENVELOPE_DRAWN);
}

Outcome loadSampler(uint64_t track, const std::string& file)
{
    if (!P) return { false, samplerMissing() };
    // Loading a sound can also post plug-in defaults to MixConsole History.
    const OwnChange change;
    return samplerOutcome(P->soundLoad(H, handle(track), file.c_str()));
}

Outcome setSampler(uint64_t track, const SamplerValues& values)
{
    if (!P) return { false, samplerMissing() };
    std::vector<CuSamplerSet> sets;
    std::optional<CuSamplerEnvelope> e;
    for (const auto& [control, value] : values) {
        if (!ofEnvelope(control)) {
            sets.push_back({ (int)control, 0, value });
            continue;
        }
        if (!e && !(e = envelope(track))) return samplerOutcome(CU_SAMPLER_NOT_HERE);
        partOf(*e, control) = value / (control == SamplerControl::Sustain ? 100 : 1000);
    }
    if (sets.empty() && !e) return samplerOutcome(CU_ARR_OK);
    const OwnChange change;
    const int status = sets.empty() ? (int)CU_ARR_OK : P->controlsSet(H, handle(track), sets.data(), (int)sets.size());
    return samplerOutcome(status == CU_ARR_OK && e ? P->envelopeSet(H, handle(track), &*e) : status);
}

std::string samplerState(uint64_t track)
{
    const int size = P ? P->stateGet(handle(track), nullptr, 0) : 0;
    if (size <= 0) return {};
    std::string state((size_t)size, '\0');
    return P->stateGet(handle(track), state.data(), size) == size ? state : std::string();
}

Outcome setSamplerState(uint64_t track, const std::string& state)
{
    if (!P) return { false, samplerMissing() };
    const OwnChange change;
    return samplerOutcome(P->stateSet(H, handle(track), state.data(), (int)state.size()));
}

int samplerSettleMs(uint64_t track) { return std::max(P ? P->settleMs(handle(track)) : 0, 100); }

} // namespace cunductor::host
