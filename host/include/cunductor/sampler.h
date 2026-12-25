// The sound of a Sampler Track and the simple part of its Sampler Control. UI thread. The changes only within an edit, see song.h; one
// that Cubase refuses takes the whole edit back.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "cunductor/song.h"

namespace cunductor::host {

std::string samplerMissing();                       // "" = Sampler Tracks can be read and set here, else why not

struct SamplerSound {
    std::string file;                               // the whole path, "" = the track has no sound
    bool missing = false;                           // the file is not there any more: the track is silent
    double seconds = 0;                             // 0 = the file cannot be read
};
std::optional<SamplerSound> samplerSound(uint64_t track);       // none = no Sampler Track, or it cannot be read

// The numbers of the core, and behind them the volume envelope, which is no control for it.
enum class SamplerControl {
    RootKey = 1, FixedPitch, Octave, Coarse, Fine, Start, End, TriggerMode, LoopMode, LoopStart, LoopEnd, LoopCrossfade, FadeIn, FadeOut, Gain,
    Volume, Pan, Mono, Voices, EnvelopeMode, Filter, FilterType, FilterShape, Cutoff, Reso, KeyLow, KeyHigh,
    Attack = 101, Decay, Sustain, Release,
};
using SamplerValues = std::vector<std::pair<SamplerControl, double>>;       // in the units of requests/src/steps/sampler_values.h
std::optional<double> samplerValue(uint64_t track, SamplerControl control);     // of the envelope what comes nearest to a drawn one
bool samplerEnvelopeDrawn(uint64_t track);          // it has a shape that attack, decay, sustain and release do not tell

Outcome loadSampler(uint64_t track, const std::string& file);   // everything that was set on the old sound goes
Outcome setSampler(uint64_t track, const SamplerValues& values);

// All that is heard of it, also what cannot be read here, for the way back. The same bytes = nothing was changed. "" = it cannot be read.
std::string samplerState(uint64_t track);
Outcome setSamplerState(uint64_t track, const std::string& state);
int samplerSettleMs(uint64_t track);                // so long after a change its plug-in may not be written by parameter.h

} // namespace cunductor::host
