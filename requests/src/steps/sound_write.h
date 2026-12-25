// A preset file goes into a running plug-in, and whether the plug-in took it.
#pragma once
#include <memory>
#include <optional>
#include <string>

#include "cunductor/json.h"
#include "cunductor/plugin_state.h"
#include "cunductor/preset.h"
#include "cunductor/step.h"

namespace cunductor::requests {

struct Sound {
    presets::Preset preset;
    Words name;                     // as he reads it
    host::KeptState kept;           // instead of a file, see kept_sounds.h
};
using SoundRef = std::shared_ptr<const Sound>;

// By the id of cunductor_find, or of kept_sounds.h. The index has to be read, see sounds.h.
struct SoundMeant {
    SoundRef sound;
    const char* reason = "";        // without a sound
    std::string why;
};
SoundMeant soundMeant(const std::string& id, const std::string& identity, const std::string& plugin);

// Settings written now would become automation, and that would hold every later sound: what he has to do first. "" = nothing.
Words automationInTheWay(uint64_t device);

class SoundWriting {
public:
    explicit SoundWriting(SoundRef sound) : sound_(std::move(sound)) {}

    // Done = the plug-in has been given it. What it held before is kept.
    edit::Progress write(uint64_t device);
    // Whether it took it. Empty = it is not there yet, ask again.
    std::optional<edit::Reading> read(uint64_t device);
    const host::KeptState& before() const { return before_; }
    // The same for the way back to before().
    edit::Progress writeBack(uint64_t device);
    std::optional<edit::Reading> readBack(uint64_t device);

private:
    const SoundRef sound_;
    host::KeptState before_;
    presets::State meant_;

    std::optional<edit::Reading> compare(uint64_t device, const presets::State& meant, const edit::Value& name);
    int asked_ = 0;
};

// What he has set there, for edit::Check::his, and the member "sound" for a step that loads it again.
Words settingsText(const std::string& plugin, const host::KeptState& state);
Json keptAs(const std::string& plugin, const host::KeptState& state);

enum class Alike { Yes, No, CannotTell };
// Two states of one plug-in, by what they hold where that can be read, not by their bytes.
Alike alike(const host::KeptState& a, const host::KeptState& b);

} // namespace cunductor::requests
