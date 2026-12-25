// {"kind":"sound.set","track":"t-..","sound":"s-.."}      or      "plugin":"p-.." instead of "track"
#include "cunductor/texts.h"
#include "chain_step.h"
#include "cunductor/messages.h"
#include "list.h"
#include "names.h"
#include "plug.h"
#include "sound_write.h"
#include "under_curve.h"

namespace cunductor::requests {
namespace {

class SoundStep final : public ChainStep {
public:
    SoundStep(PlugRef plug, SoundRef sound, edit::Description what) : ChainStep(std::move(what)), plug_(std::move(plug)), sound_(sound), writing_(std::move(sound)) {}

    edit::Check check() override
    {
        if (plug_->made && !plug_->device) return { edit::Check::Verdict::Later, edit::Refusal::None, say("whether the new instrument takes it") };
        if (plug_->track)
            if (const Words other = otherTrack(*plug_->track); !other.empty()) return changed(other);
        return deviceMeant(*plug_) ? goes() : edit::Check{ edit::Check::Verdict::Refuse, edit::Refusal::PluginReplaced, {} };
    }

    // Its settings are too much to look at every second: only whether the plug-in is there.
    std::optional<bool> there() override { return deviceNow(*plug_) ? std::nullopt : std::optional(false); }

    // An instrument of its own task went with that.
    bool lost() override { return !plug_->made && !deviceNow(*plug_); }

    edit::Check checkPutBack(bool over) override
    {
        const uint64_t device = deviceNow(*plug_);
        if (!device) return lost() ? edit::Check{ edit::Check::Verdict::Refuse, edit::Refusal::PluginReplaced, {} } : nothingThere();
        const host::KeptState now = host::readState(device);
        if (alike(writing_.before(), now) == Alike::Yes) return nothingThere();
        if (alike(left_, now) != Alike::No) return goes();
        const Words moved = settingsMoved(plug_->track, device, plug_->name);
        return withHis(over ? goes() : !moved.empty() ? refuses(moved) : refuses(say("the settings of {0} were changed", plug_->name), edit::Refusal::HasChanged), { settingsText(plug_->name, now), {} },
                       [name = plug_->name, now] { return keptAs(name, now).dump(); });
    }

protected:
    Words saying(bool back) const override { return back ? Words() : say("Loading the sound {0}", sound_->name); }
    Words inTheWay(bool) const override { return automationInTheWay(deviceNow(*plug_)); }

    edit::Progress go(bool back, int) override
    {
        const uint64_t device = deviceNow(*plug_);
        if (!device) return { edit::Progress::Status::Nothing, say("the plug-in is not there any more") };
        return back ? writing_.writeBack(device) : writing_.write(device);
    }

    std::optional<edit::Reading> read(bool back) override
    {
        const uint64_t device = deviceNow(*plug_);
        if (!device) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("the plug-in is not there any more") };
        const std::optional<edit::Reading> r = back ? writing_.readBack(device) : writing_.read(device);
        if (r && !back) left_ = host::readState(device);
        return r;
    }

private:
    const PlugRef plug_;
    const SoundRef sound_;
    SoundWriting writing_;
    host::KeptState left_;                  // its settings as this step left them
};

} // namespace

MadeStep soundSet(const Json& args, TaskDraft& draft)
{
    const std::string &on = args["track"].str(), &id = args["plugin"].str();
    if (on.empty() == id.empty() || args["sound"].str().empty()) return noStep("bad_step", "It needs \"sound\" and one of \"track\" (for its instrument) and \"plugin\".");
    if (const std::string why = cannotChain(); !why.empty()) return noStep("unavailable", why);

    PlugRef plug;
    Words label;
    if (!id.empty()) {
        PlugMeant p = plugMeant(id, draft);
        if (!p.plug) return noStep(p.reason, p.why);
        plug = p.plug;
        label = p.label;
    } else {
        const Meant track = trackMeant(on, draft);
        if (!track.thing) return noStep(track.reason, track.why);
        plug = track.thing->instrument;
        const std::optional<host::Slot> now = plug || track.thing->made ? std::nullopt : host::readSlot(channelNow(*track.thing), host::kInstrumentSlot);
        if (!plug && (!now || !now->device)) return noStep("no_instrument", "There is no instrument on this track. instrument.set puts one there, and takes the sound with it.");
        if (!plug) plug = std::make_shared<Plug>(Plug{ track.thing, host::kInstrumentSlot, now->device, now->identity, now->name });
        label = say("{0} (instrument)", plug->name);
    }
    host::KeptState now;
    if (plug->device) {
        now = host::readState(plug->device);
        if (!now) return noStep("unreadable", "This plug-in does not give its settings, so no sound can be put into it.");
        if (plug->identity.empty()) plug->identity = now->classId;
    }
    const SoundMeant sound = soundMeant(args["sound"].str(), plug->identity, plug->name);
    if (!sound.sound) return noStep(sound.reason, sound.why);
    if (!draft.claim("sound " + std::to_string(plug->device) + (plug->device ? "" : ' ' + std::to_string((uintptr_t)plug.get()))))
        return noStep("twice", "An earlier step of this task puts a sound into this plug-in already.");

    edit::Description d;
    d.replaces = true;
    d.noun = say("sound");
    d.target = { plug->track ? plug->track->label : Words(), label, say("Sound") };
    d.old.text = !now ? say("as it starts") : now->presetName.empty() ? say("as it is set now") : Words(now->presetName);
    d.wanted.text = sound.sound->name;
    if (plug->made) d.needs = { plug->step };
    draft.touches(plug->track);
    return { std::make_unique<SoundStep>(plug, sound.sound, std::move(d)), {}, {}, {}, {}, {}, {} };
}

} // namespace cunductor::requests
