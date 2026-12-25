#include "sound_write.h"

#include <cstdlib>

#include "../kept_sounds.h"
#include "../sounds.h"
#include "cunductor/clean_text.h"
#include "cunductor/texts.h"

namespace cunductor::requests {
namespace {

constexpr int kMostAsked = 40;          // about two seconds: some plug-ins take their settings a moment later
constexpr int kPartlyAsked = 8;         // most of it is there: what is missing then does not come any more
constexpr size_t kMaxShown = 60;        // characters

presets::State stateOf(const host::PluginState& s) { return { s.classId, s.presetName, s.component, s.controller }; }

} // namespace

Words automationInTheWay(uint64_t device)
{
    if (!device || !host::automationOf(device).records) return {};
    return say("Cubase is playing with automation Write on for {0}, so stop it, or switch Write off", host::pluginName(device));
}

SoundMeant soundMeant(const std::string& id, const std::string& identity, const std::string& plugin)
{
    if (KeptSound kept = keptSound(id); kept.state) {
        if (kept.state->classId != identity) return { nullptr, "other_plugin", "The sound \"" + kept.name.en() + "\" is for another plug-in, not for " + plugin + '.' };
        return { std::make_shared<Sound>(Sound{ {}, std::move(kept.name), std::move(kept.state) }), {}, {} };
    }
    const std::optional<uint64_t> number = soundNumber(id);
    const std::shared_ptr<const SoundFile> file = number ? soundFile(*number) : nullptr;
    if (!file) return { nullptr, "no_such_sound", "There is no sound with the id \"" + id + "\". Take it from cunductor_find." };
    const presets::Entry& entry = file->entry;
    if (!file->preset) {
        soundRefused(*number, file->why.text);
        return { nullptr, "sound_unusable", "The sound \"" + entry.name + "\" cannot be loaded: " + file->why.text + '.' };
    }
    if (!presets::belongsTo(*file->preset, identity))
        return { nullptr, "other_plugin", "The sound \"" + entry.name + "\" is for " + (entry.plugin.empty() ? "another plug-in" : entry.plugin) + ", not for " + plugin + '.' };
    std::string name = panel::cleanText(file->preset->name.empty() ? entry.name : file->preset->name, kMaxShown);
    return { std::make_shared<Sound>(Sound{ *file->preset, std::move(name), {} }), {}, {} };
}

edit::Progress SoundWriting::write(uint64_t device)
{
    using S = edit::Progress::Status;
    asked_ = 0;
    if (Words why = automationInTheWay(device); !why.empty()) return { S::NotNow, std::move(why) };
    const host::KeptState now = host::readState(device);
    if (!now) return { S::Nothing, shorter("the plug-in does not give its present settings, and the sound is built on them", say("the plug-in does not give its settings")) };
    presets::Why why;
    std::optional<presets::State> state = sound_->kept ? stateOf(*sound_->kept) : presets::buildState(sound_->preset, stateOf(*now), &why);
    if (!state) return { S::Nothing, shorter(why.text, say("the sound cannot be loaded into this plug-in")) };
    before_ = now;
    meant_ = std::move(*state);
    const Words refused = host::writeState(device, { now->classId, meant_.presetName, !meant_.presetName.empty() || now->named, meant_.component, meant_.controller });
    return { refused.empty() ? S::Done : S::Nothing, refused };
}

edit::Progress SoundWriting::writeBack(uint64_t device)
{
    using S = edit::Progress::Status;
    asked_ = 0;
    if (Words why = automationInTheWay(device); !why.empty()) return { S::NotNow, std::move(why) };
    const Words refused = host::writeState(device, *before_);
    return { refused.empty() ? S::Done : S::Nothing, refused };
}

std::optional<edit::Reading> SoundWriting::read(uint64_t device) { return compare(device, meant_, { sound_->name, {} }); }

std::optional<edit::Reading> SoundWriting::readBack(uint64_t device)
{
    return compare(device, stateOf(*before_), { before_->presetName.empty() ? say("as it was") : Words(before_->presetName), {} });
}

// Partly is what a plug-in does with single values it limits or converts, and with a file of an older version.
std::optional<edit::Reading> SoundWriting::compare(uint64_t device, const presets::State& meant, const edit::Value& name)
{
    using M = presets::Match;
    const host::KeptState now = host::readState(device);
    presets::Comparison c = now ? presets::compareStates(meant, stateOf(*now)) : presets::Comparison{ .match = M::Other, .text = "the plug-in does not give its settings any more" };
    if (c.match != M::Same && c.match != M::CannotTell && ++asked_ < (c.match == M::Partly ? kPartlyAsked : kMostAsked)) return std::nullopt;
    if (c.match == M::Partly && host::automationOf(device).follows) c.text += ". Its automation Read is on: a value that has a curve follows the curve";
    switch (c.match) {
    case M::Same: return edit::Reading{ edit::Result::Applied, name, {} };
    case M::Partly: return edit::Reading{ edit::Result::Applied, name, shorter(c.text, say("{0} of {1} settings differ", c.different, c.compared)) };
    case M::CannotTell: return edit::Reading{ edit::Result::DifferentValue, name, shorter(c.text, say("it cannot be read whether the plug-in took it")) };
    case M::Other: break;
    }
    return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, shorter(c.text, say("the plug-in did not take it")) };
}

Words settingsText(const std::string& plugin, const host::KeptState& state)
{
    const std::string name = state ? panel::cleanText(state->presetName, kMaxShown) : std::string();
    return name.empty() ? say("{0} with other settings", plugin) : say("{0} with other settings, preset {1}", plugin, name);
}

Json keptAs(const std::string& plugin, const host::KeptState& state)
{
    Json j = Json::object();
    const std::string preset = state ? panel::cleanText(state->presetName, kMaxShown) : std::string();
    if (std::string id = keepSound(say("{0}, as it was set before", preset.empty() ? plugin : preset), state); !id.empty()) j.set("sound", std::move(id));
    return j;
}

Alike alike(const host::KeptState& a, const host::KeptState& b)
{
    if (!a || !b) return Alike::CannotTell;
    switch (presets::compareStates(stateOf(*a), stateOf(*b)).match) {
    case presets::Match::Same: return Alike::Yes;
    case presets::Match::CannotTell: return Alike::CannotTell;
    default: return Alike::No;
    }
}

} // namespace cunductor::requests
