// The Sampler Tracks of the made-up Cubase. Numbers, ranges and what a new sound has are those of Cubase 16.0.10.
#include <cubays/service_sampler.h>

#include <cmath>
#include <filesystem>
#include <sstream>

#include "fake_state.h"

namespace cunductor::host {
namespace {

using Sampler = FakeCubase::Sampler;

struct Range { double min, max, fresh; };
Range rangeOf(int control)
{
    switch (control) {
    case CU_SAMPLER_ROOT_KEY: return { 0, 127, 60 };
    case CU_SAMPLER_KEY_LOW: return { 0, 127, 24 };
    case CU_SAMPLER_KEY_HIGH: return { 0, 127, 96 };
    case CU_SAMPLER_OCTAVE: return { -5, 5, 0 };
    case CU_SAMPLER_COARSE: return { -12, 12, 0 };
    case CU_SAMPLER_FINE: case CU_SAMPLER_PAN: return { -100, 100, 0 };
    case CU_SAMPLER_END: return { 0, 100, 100 };
    case CU_SAMPLER_PLAY_MODE: return { 0, 3, 0 };
    case CU_SAMPLER_LOOP_MODE: case CU_SAMPLER_FILTER_TYPE: return { 0, 5, 0 };
    case CU_SAMPLER_FADE_IN: case CU_SAMPLER_FADE_OUT: return { 0, 30000, 0 };
    case CU_SAMPLER_GAIN: return { -96, 96, 0 };
    case CU_SAMPLER_VOLUME: return { -96, 12, 0 };
    case CU_SAMPLER_VOICES: return { 2, 128, 32 };
    case CU_SAMPLER_ENVELOPE_MODE: return { 0, 4, 0 };
    case CU_SAMPLER_FILTER_SHAPE: return { 0, 23, 0 };
    case CU_SAMPLER_FILTER_CUTOFF: return { 10, 22000, 22000 };
    case CU_SAMPLER_MONO: case CU_SAMPLER_FIXED_PITCH: case CU_SAMPLER_FILTER_ON: return { 0, 1, 0 };
    default: return { 0, 100, 0 };
    }
}
double valueIn(const Sampler& s, int control)
{
    const auto v = s.values.find(control);
    return v == s.values.end() ? rangeOf(control).fresh : v->second;
}

int reading(CuTrack t, Sampler*& s)
{
    auto* track = F->track(of(t));
    if (!track) return CU_ARR_GONE;
    if (!track->sampler) return CU_ARR_WRONG_KIND;
    s = &*track->sampler;
    return CU_ARR_OK;
}
template <class Do> int changing(CuTrack t, Do what)
{
    return editing([&]() -> int {
        Sampler* s = nullptr;
        if (const int status = reading(t, s)) return status;
        return F->track(of(t))->locked ? (int)CU_ARR_LOCKED : what(*s);
    });
}

std::string written(const Sampler& s)
{
    std::ostringstream o;
    o << "sampler\n" << s.file << '\n' << s.missing << ' ' << s.drawn << ' ' << s.seconds << ' ' << s.attack << ' ' << s.decay << ' ' << s.sustain << ' ' << s.release << ' ' << s.bends;
    for (int c = CU_SAMPLER_ROOT_KEY; c <= CU_SAMPLER_KEY_HIGH; ++c) o << ' ' << valueIn(s, c);
    return o.str();
}
bool readFrom(const std::string& state, Sampler& s)
{
    std::istringstream i(state);
    std::string head;
    if (!std::getline(i, head) || head != "sampler" || !std::getline(i, s.file)) return false;
    i >> s.missing >> s.drawn >> s.seconds >> s.attack >> s.decay >> s.sustain >> s.release >> s.bends;
    for (int c = CU_SAMPLER_ROOT_KEY; c <= CU_SAMPLER_KEY_HIGH; ++c) i >> s.values[c];
    return !i.fail();
}

} // namespace

void fakeSampler(CuSamplerApi& a)
{
    a = { CU_SAMPLER_API_VERSION, sizeof a };
    a.soundInfo = [](CuTrack t, CuSamplerSound* out) -> int {
        Sampler* s = nullptr;
        if (const int status = reading(t, s)) return status;
        *out = { sizeof *out };
        if (s->file.empty()) return CU_ARR_OK;
        out->flags = CU_SAMPLER_LOADED | (s->missing ? CU_SAMPLER_MISSING : 0u);
        out->seconds = s->missing ? 0 : s->seconds;
        copy(s->file, out->fileUtf8, sizeof out->fileUtf8);
        return CU_ARR_OK;
    };
    a.controlInfo = [](CuTrack t, int control, CuSamplerValue* out) -> int {
        Sampler* s = nullptr;
        if (const int status = reading(t, s)) return status;
        if (control < CU_SAMPLER_ROOT_KEY || control > CU_SAMPLER_KEY_HIGH) return CU_ARR_BAD_ARG;
        const Range r = rangeOf(control);
        *out = { sizeof *out };
        out->control = control;
        out->value = valueIn(*s, control);
        out->min = r.min;
        out->max = r.max;
        return CU_ARR_OK;
    };
    a.envelopeInfo = [](CuTrack t, CuSamplerEnvelope* out) -> int {
        Sampler* s = nullptr;
        if (const int status = reading(t, s)) return status;
        *out = { sizeof *out };
        out->flags = s->drawn ? CU_SAMPLER_ENVELOPE_DRAWN : 0u;
        out->attack = s->attack, out->decay = s->decay, out->sustain = s->sustain, out->release = s->release;
        return CU_ARR_OK;
    };
    a.soundLoad = [](const CuHost*, CuTrack t, const char* file) -> int {
        return changing(t, [&](Sampler& s) -> int {
            std::string name = file;
            std::replace(name.begin(), name.end(), '/', '\\');       // as the plug-in writes a path
            if (name == F->notTaken && F->notTakenTimes) return F->notTakenTimes -= F->notTakenTimes > 0, CU_SAMPLER_NOT_TAKEN;
            if (!name.ends_with(".wav") && !name.ends_with(".aiff")) return CU_SAMPLER_FILE_REFUSED;
            s = { name };
            return CU_ARR_OK;
        });
    };
    a.controlsSet = [](const CuHost*, CuTrack t, const CuSamplerSet* sets, int count) -> int {
        return changing(t, [&](Sampler& s) -> int {
            for (int i = 0; i < count; ++i) {
                const Range r = rangeOf(sets[i].control);
                if (sets[i].value < r.min || sets[i].value > r.max) return CU_ARR_OUT_OF_RANGE;
                s.values[sets[i].control] = sets[i].value;
            }
            return valueIn(s, CU_SAMPLER_START) >= valueIn(s, CU_SAMPLER_END) ? (int)CU_ARR_OUT_OF_RANGE : (int)CU_ARR_OK;
        });
    };
    a.envelopeSet = [](const CuHost*, CuTrack t, const CuSamplerEnvelope* e) -> int {
        return changing(t, [&](Sampler& s) -> int {
            s.attack = e->attack, s.decay = e->decay, s.sustain = e->sustain, s.release = e->release, s.drawn = false;
            return CU_ARR_OK;
        });
    };
    a.stateGet = [](CuTrack t, void* buf, int cap) -> int {
        Sampler* s = nullptr;
        if (const int status = reading(t, s)) return status;
        const std::string all = written(*s);
        if (buf && cap >= (int)all.size()) std::memcpy(buf, all.data(), all.size());
        return (int)all.size();
    };
    a.stateSet = [](const CuHost*, CuTrack t, const void* data, int size) -> int {
        return changing(t, [&](Sampler& s) -> int {
            Sampler now;
            if (!readFrom(std::string((const char*)data, (size_t)size), now)) return CU_SAMPLER_OTHER_STATE;
            s = now;
            return CU_ARR_OK;
        });
    };
    a.settleMs = [](CuTrack t) -> int {
        Sampler* s = nullptr;
        const int status = reading(t, s);
        return status ? status : 100;
    };
}

double FakeCubase::sampler(uint64_t t, int control)
{
    const Track* on = track(t);
    return on && on->sampler ? valueIn(*on->sampler, control) : NAN;
}

} // namespace cunductor::host
