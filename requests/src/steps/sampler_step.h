// The two steps on a Sampler Track: another sound, and values of the Sampler Control. Both are part of the task's one edit.
#pragma once
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/audio_file.h"
#include "cunductor/step.h"
#include "sampler_values.h"
#include "thing.h"

namespace cunductor::requests {

struct SampleChange {
    ThingRef track;
    std::string file, name;         // the whole path, and the file's name
    AudioFile was;                  // as he was told
    std::shared_ptr<std::string> copied;
    std::string old;                // the file the track plays now; of a new track ""
};
std::unique_ptr<edit::Step> sampleStep(SampleChange change, edit::Description what, std::shared_ptr<SongEdit> edit);

struct SamplerChange {
    const SamplerName* name = nullptr;
    double wanted = 0;
    std::optional<double> seen;     // as the client read it; none = an earlier step gives the track its sound
    std::optional<host::CurveTarget> curve;         // where its automation is; none = it has none, or the track is still to be made
};
Words listed(const std::vector<SamplerChange>& values, bool old);       // "Cutoff 8000 Hz, Release 200 ms"
std::unique_ptr<edit::Step> samplerStep(ThingRef track, std::vector<SamplerChange> values, edit::Description what, std::shared_ptr<SongEdit> edit);

} // namespace cunductor::requests
