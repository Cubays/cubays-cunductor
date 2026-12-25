// The only file that calls the core service cubays.exp.mixer.
#include "cunductor/mixer.h"

#include <cubays/service_mixer.h>

#include <algorithm>

#include "cunductor/modulation.h"
#include "cunductor/own_change.h"
#include "cunductor/texts.h"
#include "internal.h"

namespace cunductor::host {
namespace {

const CuMixerApi* M = nullptr;
std::string g_missing = "Cunductor has not started";

uint32_t bit(MixValue v) { return v == MixValue::Volume ? CU_MIX_VOLUME : v == MixValue::Pan ? CU_MIX_PAN : v == MixValue::Mute ? CU_MIX_MUTE : CU_MIX_SOLO; }

std::string withDb(std::string text, bool db)
{
    return db && text.find_first_of("0123456789") != std::string::npos ? text + " dB" : text;
}

Words whyNot(int status)
{
    switch (status) {
    case CU_MIX_GONE:
    case CU_MIX_OTHER_PROJECT: return say("the mixer channel is not there any more");
    case CU_MIX_NO_VALUE: return say("this mixer channel has no such value");
    case CU_MIX_OTHER_PANNER: return say("the pan of this channel is not one number: another kind of panner, or none");
    case CU_MIX_OUT_OF_RANGE: return say("the value is outside what the fader can do");
    case CU_MIX_SOLO_ACTIVE: return say("something is soloed, and then a mute does not stay");
    case CU_MIX_BUSY: return say("the control or a dialog is in use in Cubase");
    default: return say("Cubase did not take it ({0})", status);
    }
}

} // namespace

void startMixer(const CuHost* h)
{
    M = cuGetMixerApi(h);
    g_missing.clear();
    if (!M) g_missing = "the Cubays core cannot set the mixer in this Cubase version";
#define NEED(fn) \
    if (M && !CU_SVC_HAS_FN(CuMixerApi, M, fn)) { M = nullptr; g_missing = "the mixer service of this Cubays core has no " #fn; }
    NEED(channelOfTrack)
    NEED(outputs)
    NEED(trackOfChannel)
    NEED(channelName)
    NEED(info)
    NEED(get)
    NEED(set)
    NEED(toText)
    NEED(fromText)
    NEED(toNormalized)
    NEED(automation)
    NEED(soloState)
    NEED(linked)
#undef NEED
}

std::string mixerMissing() { return g_missing; }

uint64_t channelOf(uint64_t track) { return M && track ? M->channelOfTrack((CuTrack)(uintptr_t)track) : 0; }

uint64_t someOutput()
{
    CuDeviceId id = 0;
    return M && M->outputs(&id, 1) > 0 ? id : 0;
}

std::vector<uint64_t> outputs()
{
    CuDeviceId ids[64]{};
    const int n = M ? M->outputs(ids, 64) : 0;
    return { ids, ids + std::clamp(n, 0, 64) };
}

std::string channelName(uint64_t channel)
{
    char buf[512]{};
    return M && M->channelName(channel, buf, sizeof buf) > 0 ? buf : "";
}

uint64_t trackOf(uint64_t channel) { return M ? (uint64_t)(uintptr_t)M->trackOfChannel(channel) : 0; }

MixRead readMixValue(uint64_t channel, MixValue which, MixState& out)
{
    out = {};
    if (!M || !channel) return MixRead::Gone;
    CuMixValue v{ sizeof v };
    switch (M->get(channel, bit(which), &v)) {
    case CU_MIX_OK: break;
    case CU_MIX_GONE:
    case CU_MIX_OTHER_PROJECT: return MixRead::Gone;
    case CU_MIX_NO_VALUE: return MixRead::NoValue;
    case CU_MIX_OTHER_PANNER: return MixRead::OtherPanner;
    default: return MixRead::Failed;
    }
    out.value = v.value;
    out.min = v.min;
    out.max = v.max;
    out.place = v.normalized;
    if (which == MixValue::Volume || which == MixValue::Pan) {
        out.text = withDb(v.textUtf8, v.unit == CU_MIX_UNIT_DB);
        if (const std::optional<double> own = ownSetting({ which == MixValue::Volume ? ModulatedValue::Kind::Volume : ModulatedValue::Kind::Pan, channel }))
            out.value = *own, out.place = mixPlace(channel, which, *own).value_or(out.place), out.text = mixText(channel, which, *own);
    }
    if (which == MixValue::Mute) {
        out.mutedBySolo = (v.flags & CU_MIX_MUTED_BY_SOLO) != 0;
        if (out.mutedBySolo) out.value = out.place = 0;
    }
    return MixRead::Ok;
}

MixRead readMix(uint64_t channel, MixValue which, MixState& out)
{
    if (const MixRead r = readMixValue(channel, which, out); r != MixRead::Ok) return r;
    CuMixChannelInfo info{ sizeof info };
    if (M->info(channel, &info) != CU_MIX_OK) return MixRead::Failed;
    out.midi = info.kind == CU_MIX_KIND_MIDI;
    if (which == MixValue::Mute || which == MixValue::Solo) out.text = mixText(channel, which, out.value);
    return MixRead::Ok;
}

std::optional<double> mixFromText(uint64_t channel, MixValue which, const std::string& text)
{
    double v = 0;
    if (!M || M->fromText(channel, bit(which), text.c_str(), &v) != CU_MIX_OK) return std::nullopt;
    return v;
}

std::string mixText(uint64_t channel, MixValue which, double value)
{
    char buf[64]{};
    if (!M || M->toText(channel, bit(which), value, buf, sizeof buf) < 0) return {};
    CuMixChannelInfo info{ sizeof info };
    return withDb(buf, which == MixValue::Volume && M->info(channel, &info) == CU_MIX_OK && info.kind == CU_MIX_KIND_AUDIO);
}

std::optional<double> mixPlace(uint64_t channel, MixValue which, double value)
{
    double p = 0;
    if (!M || M->toNormalized(channel, bit(which), value, &p) != CU_MIX_OK) return std::nullopt;
    return p;
}

bool soloIsOn(uint64_t channel)
{
    CuMixSoloState s{ sizeof s };
    return !M || M->soloState(channel, &s) != CU_MIX_OK || !s.muteSettable;
}

std::optional<MixSwitches> readSwitches(uint64_t channel)
{
    CuMixSoloState s{ sizeof s };
    if (!M || !channel || M->soloState(channel, &s) != CU_MIX_OK) return std::nullopt;
    return MixSwitches{ s.ownMute != 0, s.soloed != 0 };
}

bool leavesRow(uint64_t channel, MixValue which)
{
    CuMixChannelInfo i{ sizeof i };
    return !M || M->info(channel, &i) != CU_MIX_OK || !(i.values & bit(which)) || (i.historyValues & bit(which));
}

MixAutomation mixAutomation(uint64_t channel, MixValue which)
{
    CuMixAutomation a{ sizeof a };
    if (!M || M->automation(channel, bit(which), &a) != CU_MIX_OK) return {};
    return { a.holds > 0 ? Curve::None : a.holds == 0 ? Curve::Holds : Curve::Unknown, a.writeEnabled != 0 };
}

std::vector<uint64_t> linkedTo(uint64_t channel, MixValue which)
{
    const int n = M ? M->linked(channel, bit(which), nullptr, 0) : 0;
    if (n <= 0) return {};
    std::vector<CuDeviceId> ids((size_t)n);
    ids.resize((size_t)std::clamp(M->linked(channel, bit(which), ids.data(), n), 0, n));
    return { ids.begin(), ids.end() };
}

std::vector<uint64_t> takesAlong(uint64_t channel, MixValue which)
{
    CuMixChannelInfo i{ sizeof i };
    const bool leads = M && M->info(channel, &i) == CU_MIX_OK && (i.leadsValues & bit(which));
    return leads ? linkedTo(channel, which) : std::vector<uint64_t>();
}

MixWritten writeMix(uint64_t channel, MixValue which, double value, bool onlyThis)
{
    if (!M) return { MixWrite::Refused, g_missing };
    CuMixEdit want{ sizeof want, bit(which) };
    if (which == MixValue::Volume) want.volume = value;
    if (which == MixValue::Pan) want.pan = value;
    if (which == MixValue::Mute) want.mute = value != 0;
    if (which == MixValue::Solo) want.solo = value != 0;
    if (onlyThis) want.flags = CU_MIX_ONLY_THIS;
    const bool level = which == MixValue::Volume, modulated = (level || which == MixValue::Pan) && ownSetting({ level ? ModulatedValue::Kind::Volume : ModulatedValue::Kind::Pan, channel });
    OwnChange change({ .what = Own::What::Mix, .channel = channel, .value = which, .others = onlyThis ? std::vector<uint64_t>() : linkedTo(channel, which),
                       .to = mixPlace(channel, which, value), .text = mixText(channel, which, value), .modulated = modulated });
    const int status = M->set(H, channel, &want, nullptr);
    if (status >= 0) return { MixWrite::Done, {} };
    if (status == CU_MIX_LINKED) return { MixWrite::OnlyWithOthers, {} };
    return { MixWrite::Refused, whyNot(status) };
}

} // namespace cunductor::host
