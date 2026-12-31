#include "fake_state.h"

#include <cmath>
#include <cstdlib>

namespace cunductor::host {
namespace {

// ---- mixer: a channel has the first number of its track; 1 is Stereo Out in every project

constexpr uint64_t kOut = 1;
bool isSecond(uint64_t id) { return id == 2 && F->secondOutput; }

FakeCubase::Track* trackWith(uint64_t channel)
{
    const auto t = std::find_if(F->tracks.begin(), F->tracks.end(), [&](const auto& x) { return x.channel == channel; });
    return t == F->tracks.end() ? nullptr : &*t;
}
FakeCubase::Channel* channel(uint64_t id)
{
    if (id != kOut && !isSecond(id) && !trackWith(id)) return nullptr;
    return &F->channels[id];
}
double get(const FakeCubase::Channel& c, uint32_t which)
{
    return which == CU_MIX_VOLUME ? c.volume : which == CU_MIX_PAN ? c.pan : which == CU_MIX_MUTE ? c.mute : c.solo;
}
void put(FakeCubase::Channel& c, uint32_t which, double v)
{
    if (which == CU_MIX_VOLUME) c.volume = std::clamp(v, c.midi ? -1.0 : -255.0, c.midi ? 127.0 : 12.04);
    if (which == CU_MIX_PAN) c.pan = v;
    if (which == CU_MIX_MUTE) c.mute = v != 0;
    if (which == CU_MIX_SOLO) c.solo = v != 0;
}
bool anySolo()
{
    return std::any_of(F->channels.begin(), F->channels.end(), [](const auto& c) { return c.second.solo; });
}
std::string number(double v, uint32_t which, bool midi)
{
    char buf[32];
    if (which == CU_MIX_MUTE || which == CU_MIX_SOLO) return v != 0 ? "On" : "Off";
    if (midi) return v < (which == CU_MIX_PAN ? -63 : 0) ? "Off" : std::to_string((int)v);
    if (which == CU_MIX_VOLUME) {
        if (v <= -120.5) return "-oo";
        snprintf(buf, sizeof buf, "%+.2f", v);
        return v == 0 ? "0.00" : buf;
    }
    if (std::fabs(v) < 0.5) return "C";
    return (v < 0 ? "L" : "R") + std::to_string((int)std::lround(std::fabs(v)));
}
double position(const FakeCubase::Channel& c, uint32_t which, double v)
{
    if (which == CU_MIX_VOLUME) return c.midi ? (v + 1) / 128 : std::clamp((v + 90) / 102.04, 0.0, 1.0);
    if (which == CU_MIX_PAN) return c.midi ? (v + 64) / 127 : (v + 100) / 200;
    return v;
}
std::vector<uint64_t> movesAlong(uint64_t id, uint32_t which)
{
    std::vector<uint64_t> out;
    for (const auto& l : F->links) {
        if (!(l.which & which)) continue;
        const bool in = std::find(l.tracks.begin(), l.tracks.end(), id) != l.tracks.end();
        if (l.leader ? l.leader != id : !in) continue;
        for (uint64_t t : l.tracks)
            if (t != id && std::find(out.begin(), out.end(), t) == out.end()) out.push_back(t);
    }
    return out;
}
bool leads(uint64_t id, uint32_t which)
{
    return std::any_of(F->links.begin(), F->links.end(), [&](const auto& l) { return l.leader == id && (l.which & which); });
}

CuDeviceId channelOfTrack(CuTrack t)
{
    const auto* track = find(F->listed, of(t)) ? F->track(of(t)) : nullptr;
    return track && !track->disabled ? track->channel : 0;
}
CuTrack trackOfChannel(CuDeviceId id)
{
    const auto* t = id == kOut || isSecond(id) ? nullptr : trackWith(id);
    return t && find(F->listed, t->handle) ? handle(t->handle) : nullptr;
}
int outputs(CuDeviceId* out, int cap)
{
    if (out && cap > 0) *out = kOut;
    if (out && cap > 1 && F->secondOutput) out[1] = 2;
    return F->secondOutput ? 2 : 1;
}
int channelName(CuDeviceId id, char* buf, int cap)
{
    if (!channel(id)) return CU_MIX_GONE;
    return copy(id == kOut ? "Stereo Out" : isSecond(id) ? "Stereo Out 2" : trackWith(id)->name, buf, cap);
}
int info(CuDeviceId id, CuMixChannelInfo* out)
{
    const auto* c = channel(id);
    if (!c) return CU_MIX_GONE;
    out->kind = c->midi ? CU_MIX_KIND_MIDI : CU_MIX_KIND_AUDIO;
    out->values = CU_MIX_VOLUME | CU_MIX_MUTE | CU_MIX_SOLO | (c->twoPans || c->noPan || c->vca ? 0u : CU_MIX_PAN);
    out->historyValues = c->midi ? 0u : out->values & (CU_MIX_VOLUME | CU_MIX_PAN);
    out->flags = c->vca ? CU_MIX_IS_VCA : 0u;
    for (const auto& l : F->links)
        if (!l.leader && std::find(l.tracks.begin(), l.tracks.end(), id) != l.tracks.end()) out->flags |= CU_MIX_IN_GROUP;
    for (uint32_t which : { CU_MIX_VOLUME, CU_MIX_PAN, CU_MIX_MUTE })
        if (leads(id, which)) out->leadsValues |= which;
    return CU_MIX_OK;
}
int getValue(CuDeviceId id, uint32_t which, CuMixValue* out)
{
    const auto* c = channel(id);
    if (!c) return CU_MIX_GONE;
    if (which == CU_MIX_PAN && (c->twoPans || c->noPan)) return CU_MIX_OTHER_PANNER;
    if (which == CU_MIX_PAN && c->vca) return CU_MIX_NO_VALUE;
    const bool volume = which == CU_MIX_VOLUME, pan = which == CU_MIX_PAN;
    out->unit = c->midi && (volume || pan) ? CU_MIX_UNIT_MIDI : volume ? CU_MIX_UNIT_DB : pan ? CU_MIX_UNIT_PAN : CU_MIX_UNIT_SWITCH;
    out->flags = 0;
    out->value = get(*c, which) + ((volume && isMoved(CU_MODULATION_VOLUME, id)) || (pan && isMoved(CU_MODULATION_PAN, id)) ? 5 : 0);
    if (which == CU_MIX_MUTE && !c->mute && !c->solo && anySolo()) {
        out->value = 1;
        out->flags = CU_MIX_MUTED_BY_SOLO;
    }
    out->min = volume ? (c->midi ? -1 : CU_MIX_SILENCE_DB) : pan ? (c->midi ? -64 : -100) : 0;
    out->max = volume ? (c->midi ? 127 : 12.04) : pan ? (c->midi ? 63 : 100) : 1;
    out->normalized = position(*c, which, out->value);
    snprintf(out->textUtf8, sizeof out->textUtf8, "%s", number(out->value, which, c->midi).c_str());
    return CU_MIX_OK;
}
// What Cubase notes of a value that went from `old` to what it is now.
FakeCubase::MixMove noted(uint64_t id, uint32_t which, double old)
{
    const auto& c = F->channels[id];
    const double moved = which == CU_MIX_VOLUME && isMoved(FakeCubase::Moves::kVolume, id) ? -3 : 0;     // by a modulator, at this moment
    const double v = get(c, which) + moved;
    old += moved;
    const auto text = [&](double x) { return number(x, which, c.midi); };
    const bool pan = which == CU_MIX_PAN;       // a parameter of the panner, as in Cubase
    return { id, id, pan ? which : 0x401u, pan ? "Standard Panner" : id == kOut ? "Stereo Out" : trackWith(id)->name, pan ? "Pan" : "Volume", position(c, which, old), position(c, which, v), text(old), text(v), true, pan };
}
bool isNoted(uint64_t id, uint32_t which) { return !F->channels[id].midi && (which == CU_MIX_VOLUME || which == CU_MIX_PAN); }

int set(const CuHost*, CuDeviceId id, const CuMixEdit* want, CuMixResult*)
{
    auto* c = channel(id);
    const uint32_t which = want->which;
    if (!c) return CU_MIX_GONE;
    if (F->busy) return CU_MIX_BUSY;
    CuMixValue now{ sizeof now };
    if (const int s = getValue(id, which, &now)) return s;
    const double v = which == CU_MIX_VOLUME ? want->volume : which == CU_MIX_PAN ? want->pan : which == CU_MIX_MUTE ? want->mute : want->solo;
    if (!(v <= now.max) || v < now.min) return CU_MIX_OUT_OF_RANGE;
    if (which == CU_MIX_MUTE && anySolo()) return CU_MIX_SOLO_ACTIVE;
    const bool only = (want->flags & CU_MIX_ONLY_THIS) != 0;
    if (only && leads(id, which)) return CU_MIX_LINKED;
    const double old = get(*c, which);
    if (old == v) return CU_MIX_OK;
    ++F->writes;
    if (which == CU_MIX_VOLUME || which == CU_MIX_PAN) F->noting = 6;
    if (c->holds != 0) put(*c, which, v);
    std::vector<FakeCubase::MixMove> moves;
    if (isNoted(id, which) && get(*c, which) != old) moves.push_back(noted(id, which, old));
    if (!only)
        for (uint64_t t : movesAlong(id, which)) {
            auto& other = F->channels[t];
            const double was = get(other, which), to = which == CU_MIX_MUTE ? v : was + v - old;
            if (c->vca) F->late.push_back({ t, to });
            else put(other, which, to);
            if (!c->vca && isNoted(t, which)) moves.push_back(noted(t, which, was));
        }
    F->moved(std::move(moves));
    return get(*c, which) == v ? CU_MIX_OK : CU_MIX_NOT_HELD;
}
int toText(CuDeviceId id, uint32_t which, double v, char* buf, int cap)
{
    const auto* c = channel(id);
    return c ? copy(number(v, which, c->midi), buf, cap) : CU_MIX_GONE;
}
int fromText(CuDeviceId id, uint32_t which, const char* text, double* out)
{
    const auto* c = channel(id);
    if (!c) return CU_MIX_GONE;
    std::string s = text;
    if (which == CU_MIX_PAN && !c->midi && s == "C") { *out = 0; return CU_MIX_OK; }
    double sign = 1;
    if (which == CU_MIX_PAN && !c->midi && (s[0] == 'L' || s[0] == 'R')) sign = s[0] == 'L' ? -1 : 1, s.erase(0, 1);
    if (which == CU_MIX_VOLUME && !c->midi && s == "-oo") { *out = CU_MIX_SILENCE_DB; return CU_MIX_OK; }
    char* end = nullptr;
    const double v = std::strtod(s.c_str(), &end);
    while (*end == ' ') ++end;
    if (end == s.c_str() || (*end && !(which == CU_MIX_VOLUME && !c->midi && !std::strcmp(end, "dB")))) return CU_MIX_BAD_TEXT;
    *out = sign * v;
    return CU_MIX_OK;
}
int toNormalized(CuDeviceId id, uint32_t which, double v, double* out)
{
    const auto* c = channel(id);
    if (!c) return CU_MIX_GONE;
    *out = position(*c, which, v);
    return CU_MIX_OK;
}
int automation(CuDeviceId id, uint32_t which, CuMixAutomation* a)
{
    const auto* c = channel(id);
    if (!c) return CU_MIX_GONE;
    a->holds = c->holds;
    const int kind = which == CU_MIX_VOLUME ? CU_AUTO_VOLUME : which == CU_MIX_PAN ? CU_AUTO_PAN : which == CU_MIX_MUTE ? CU_AUTO_MUTE : 0;
    for (const auto& t : F->tracks)
        for (const auto& curve : t.curves)
            if (t.channel == id && curve.kind == kind && curveMoves(t, curve)) a->holds = 0;
    a->writeEnabled = c->write;
    return CU_MIX_OK;
}
int soloState(CuDeviceId id, CuMixSoloState* s)
{
    if (!channel(id)) return CU_MIX_GONE;
    const auto& c = *channel(id);
    s->muteSettable = !anySolo();
    s->ownMute = c.mute;
    s->soloed = c.solo;
    s->mutedBySolo = !c.mute && !c.solo && anySolo();
    s->mutedNow = s->ownMute || s->mutedBySolo;
    return CU_MIX_OK;
}
int linked(CuDeviceId id, uint32_t which, CuDeviceId* out, int cap)
{
    const std::vector<uint64_t> all = movesAlong(id, which);
    for (int i = 0; out && i < cap && i < (int)all.size(); ++i) out[i] = all[(size_t)i];
    return (int)all.size();
}

} // namespace

void FakeCubase::fader(uint64_t t, double db)
{
    const uint64_t id = channelOf(t);
    const double old = std::exchange(channels[id].volume, db);
    if (isNoted(id, CU_MIX_VOLUME)) moved({ noted(id, CU_MIX_VOLUME, old) });
}

void fakeMixer(CuMixerApi& mixer)
{
    mixer = { CU_MIXER_API_VERSION, sizeof mixer };
    mixer.channelOfTrack = channelOfTrack;
    mixer.trackOfChannel = trackOfChannel;
    mixer.outputs = outputs;
    mixer.channelName = channelName;
    mixer.info = info;
    mixer.get = getValue;
    mixer.set = set;
    mixer.toText = toText;
    mixer.fromText = fromText;
    mixer.toNormalized = toNormalized;
    mixer.automation = automation;
    mixer.soloState = soloState;
    mixer.linked = linked;
}

} // namespace cunductor::host
