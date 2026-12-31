#include "slot_step.h"

#include "cunductor/counted.h"
#include "cunductor/texts.h"
#include "chain_step.h"
#include "kept_curves.h"
#include "modulation_kept.h"
#include "side_chain_kept.h"
#include "strip_names.h"
#include "under_curve.h"

namespace cunductor::requests {
namespace {

constexpr int kSame = 10, kMostReads = 60;              // half a second at rest, three seconds at most

edit::Description describe(const SlotChange& c)
{
    const Plug& p = *c.plug;
    const bool gone = p.identity.empty(), fresh = !c.old.device;
    edit::Description d;
    d.action = gone ? edit::Action::Delete : fresh ? edit::Action::Create : edit::Action::Change;
    d.replaces = !fresh;
    d.noun = p.slot == host::kInstrumentSlot ? say("instrument") : host::isModulatorSlot(p.slot) ? say("modulator") : placeAt(p.slot) ? say("strip module") : say("insert plug-in");
    d.target = { p.track->label, slotName(p.slot) };
    d.old.text = c.old.name;
    d.wanted.text = gone ? say("empty") : c.sound ? say("{0}, sound {1}", p.name, c.sound->name) : !c.start.like.empty() ? say("{0}, as on {1}", p.name, c.start.like) : Words(p.name);
    d.canPutBack = !c.old.missing;
    if (c.old.missing) {
        if (!c.old.lost.empty()) d.note = say("Lost: {0}", c.old.lost);
    } else {
        if (!c.old.lostForGood.empty()) d.note = say("Put back does not bring: {0}", c.old.lostForGood);
        if (c.old.automated) {
            const Words curves = say("Its automation goes with it. Put back writes it again");
            d.note = d.note.empty() ? curves : say("{0}. {1}", d.note, curves);
        }
        if (KeptSideChain side; side.keep(c.old.device ? channelNow(*p.track) : 0, p.slot), !side.empty()) {
            const Words fed = say("Its side-chain goes with it. Put back sets it again");
            d.note = d.note.empty() ? fed : say("{0}. {1}", d.note, fed);
        }
        if (KeptModulation moves; moves.keep(c.old.device ? channelNow(*p.track) : 0, c.old.device), !moves.empty()) {
            const Words again = say("Its modulation goes with it. Put back sets it again");
            d.note = d.note.empty() ? again : say("{0}. {1}", d.note, again);
        }
    }
    if (p.track->made) d.needs = { p.track->step };
    return d;
}

class SlotStep final : public ChainStep {
public:
    explicit SlotStep(SlotChange c) : ChainStep(requests::describe(c)), plug_(std::move(c.plug)), old_(std::move(c.old)), sound_(c.sound), start_(std::move(c.start)), writing_(c.sound) {}

    edit::Check check() override
    {
        Thing& track = *plug_->track;
        if (!track.handle) return notYet(track, say("whether the new track takes it"));
        if (const Words other = otherTrack(track); !other.empty()) return changed(other);
        const uint64_t channel = channelNow(track);
        const std::optional<host::Slot> now = host::readSlot(channel, plug_->slot);
        if (!now) return refuses(say("the track has no such slot"));
        if (!asRead(*now)) return changed(inSlot(*now));
        return checkOf(plug_->identity.empty() ? host::removePlugin(channel, plug_->slot, now->device, true)
                                               : host::loadPlugin(channel, plug_->slot, { plug_->identity, now->device }, true));
    }

    std::optional<bool> there() override
    {
        // A plug-in that came back can have been moved since: its old slot is empty, and it is not gone.
        if (plug_->identity.empty() && host::pluginThere(was_.device)) return false;
        const uint64_t channel = channelNow(*plug_->track);
        const std::optional<host::Slot> now = channel ? host::readSlot(channel, plug_->slot) : std::nullopt;
        if (!now) return false;
        if (plug_->identity == was_.identity && now->device == was_.device) return false;
        if (now->identity == plug_->identity || isBare(*now)) return true;
        return now->identity == was_.identity ? std::optional(false) : std::nullopt;    // a third one: his
    }

    edit::Check checkPutBack(bool over) override
    {
        const uint64_t channel = channelNow(*plug_->track);
        const std::optional<host::Slot> now = channel ? host::readSlot(channel, plug_->slot) : std::nullopt;
        if (!now) return refuses(notFoundAgain(say("the track")));
        const bool same = was_.identity == plug_->identity;     // the same plug-in anew: only its number tells the two apart
        if (!isBare(*now) && (same ? now->device == was_.device : now->identity == was_.identity)) return nothingThere();
        over_ = over;
        const bool other = !goesBackFrom(*now);
        const host::KeptState set = now->device && !now->missing ? host::readState(now->device) : nullptr;
        if (!other && (!now->device || alike(left_, set) != Alike::No)) return checkOf(change(channel, now->device, true));
        const Words moved = other ? Words() : settingsMoved(plug_->track, now->device, plug_->name);
        const edit::Check c = over ? checkOf(change(channel, now->device, true)) : !moved.empty() ? refuses(moved) : refuses(other ? changedSlot(*now) : say("the settings of {0} were changed", plug_->name), edit::Refusal::HasChanged);
        return withHis(c, { !now->device ? say("empty") : other ? Words(now->name) : settingsText(now->name, set), {} }, [slot = plug_->slot, now = *now, set] {
            if (!now.device) return std::string();
            Json again = keptAs(now.name, set);
            if (slot == host::kInstrumentSlot) again.set("instrument", now.name);
            else if (host::isModulatorSlot(slot)) again.set("modulator", now.name);
            else if (const StripPlace* place = placeAt(slot)) again.set("place", place->word).set("module", now.name);
            else again.set("effect", now.name).set("slot", slot + 1);
            return again.dump();
        });
    }

protected:
    Words saying(bool back) const override
    {
        if (!back && loaded_) return say("Loading the sound {0}", sound_->name);
        const std::string& name = back ? was_.name : plug_->name;
        return name.empty() ? Words() : shorter("Loading " + name + ". Cubase does not answer until it is there", say("Loading {0}", name));
    }

    // Back with its settings while Write is on, every one of them would become a curve. Write is one switch for the whole channel.
    Words inTheWay(bool back) const override
    {
        const uint64_t channel = back && kept_ ? channelNow(*plug_->track) : 0;
        Words why;
        const auto look = [&](int slot) {
            if (const std::optional<host::Slot> now = host::readSlot(channel, slot); now && why.empty()) why = automationInTheWay(now->device);
        };
        for (int slot = host::kInstrumentSlot; channel && slot < host::insertSlots(channel) && why.empty(); ++slot) look(slot);
        if (channel && placeAt(plug_->slot)) look(plug_->slot);
        return why;
    }

    edit::Progress go(bool back, int turn) override
    {
        const uint64_t channel = channelNow(*plug_->track);
        if (!channel) return { edit::Progress::Status::Nothing, say("the track has no mixer channel now") };
        if (back) return turnBack(channel, turn);
        if (!turn) loaded_ = false;
        left_ = nullptr;
        same_ = reads_ = 0;
        if (loaded_) {
            const edit::Progress p = writing_.write(plug_->device);
            if (p.status == edit::Progress::Status::NotNow) return { edit::Progress::Status::Working, p.detail };       // the plug-in is there already
            why_ = p.detail;
            return { edit::Progress::Status::Done, {} };
        }
        const std::optional<host::Slot> now = host::readSlot(channel, plug_->slot);
        if (!now) return { edit::Progress::Status::Nothing, say("the track has no such slot") };
        if (!asRead(*now)) return { edit::Progress::Status::Nothing, inSlot(*now) };       // he was quicker
        const host::KeptState kept = now->device && !now->missing ? host::readState(now->device) : nullptr;
        if (now->device && !now->missing && !kept) return { edit::Progress::Status::Nothing, say("{0} does not give its settings, so it could not be put back", now->name) };
        curves_ = {};
        if (now->device) curves_.keep(plug_->track->handle, now->device);
        side_.keep(channel, plug_->slot);
        moves_.keep(channel, now->device);
        const host::ChainWritten w = plug_->identity.empty() ? host::removePlugin(channel, plug_->slot, now->device)
                                                             : host::loadPlugin(channel, plug_->slot, { plug_->identity, now->device, start_.on, start_.bypassed, start_.state });
        if (const edit::Progress p = progressOf(w); p.status != edit::Progress::Status::Done) return p;
        was_ = *now;
        kept_ = kept;
        why_ = w.why;
        if (w.how == host::ChainWritten::How::Emptied && was_.device) {
            const host::ChainWritten old = change(channel, 0, false);
            note(old);
            if (old.how == host::ChainWritten::How::Done)
                return { edit::Progress::Status::Nothing, say("{0}. {1}", w.why, was_.lost.empty() ? say("{0} is back in its place", was_.name) : say("{0} is back in its place, but not {1}", was_.name, was_.lost)) };
            why_ = say("{0}. {1}", why_, bare_ ? say("{0} is back in its place, but without its settings", was_.name) : say("{0} did not come back either", was_.name));
        }
        plug_->device = plug_->identity.empty() ? 0 : w.device;
        loaded_ = sound_ && w.how == host::ChainWritten::How::Done;
        return { loaded_ ? edit::Progress::Status::Working : edit::Progress::Status::Done, saying(false) };
    }

    std::optional<edit::Reading> read(bool back) override
    {
        const uint64_t channel = channelNow(*plug_->track);
        const std::optional<host::Slot> now = channel ? host::readSlot(channel, plug_->slot) : std::nullopt;
        if (!now || now->identity != (back ? was_.identity : plug_->identity)) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, why_ };
        if (back) return edit::Reading{ why_.empty() ? edit::Result::Applied : edit::Result::Partly, std::nullopt, backBut() };
        edit::Reading r{ edit::Result::Applied, what_.wanted, {} };
        if (sound_) {
            std::optional<edit::Reading> s = why_.empty() ? writing_.read(now->device) : edit::Reading{ edit::Result::NotConfirmed, std::nullopt, why_ };
            if (!s) return s;
            r.detail = s->detail;
            if (s->result != edit::Result::Applied) r.result = edit::Result::DifferentValue;
            if (!s->reached) r.reached = edit::Value{ say("{0}, without the sound", plug_->name), {} };
        }
        if (start_.state && !why_.empty()) r.result = edit::Result::DifferentValue, r.detail = why_;
        if (now->device && !atRest(now->device)) return std::nullopt;
        return r;
    }

private:
    // Serum goes on changing its settings for a moment after it was loaded: that is not his doing when it is put back.
    bool atRest(uint64_t device)
    {
        const host::KeptState before = std::exchange(left_, host::readState(device));
        if (!left_ || ++reads_ > kMostReads) return true;
        if (!before) return false;
        const Alike a = alike(before, left_);
        same_ = a == Alike::No ? 0 : same_ + 1;
        return a == Alike::CannotTell || same_ >= kSame;
    }

    static Words inSlot(const host::Slot& now) { return now.device ? say("\"{0}\" is in the slot now", now.name) : say("the slot is empty now"); }
    Words changedSlot(const host::Slot& now) const
    {
        if (now.device && now.identity == plug_->identity && now.device != plug_->device)
            return say("a different instance of \"{0}\" is in the slot now", now.name);
        return inSlot(now);
    }

    bool asRead(const host::Slot& now) const { return now.device == old_.device || now.identity == old_.identity; }
    bool isBare(const host::Slot& now) const { return bare_ && now.device == bare_; }
    // What this step has left there: the new plug-in, or the old one without its settings, or nothing at all.
    bool goesBackFrom(const host::Slot& now) const
    {
        const bool ours = now.device == plug_->device && now.identity == plug_->identity;
        return ours || isBare(now) || (!now.device && kept_);
    }
    void note(const host::ChainWritten& old)
    {
        bare_ = old.how == host::ChainWritten::How::NoSettings ? old.device : 0;
        if (bare_) left_ = nullptr;
    }

    // Back to what was there before; `device` is what the slot holds now.
    host::ChainWritten change(uint64_t channel, uint64_t device, bool tryOnly) const
    {
        if (!was_.device) return host::removePlugin(channel, plug_->slot, device, tryOnly);
        return host::loadPlugin(channel, plug_->slot, { was_.identity, device, was_.on, was_.bypassed, kept_, was_.device }, tryOnly);
    }
    // The plug-in first, then what went with it: its side-chain, its modulation and its curves, each a moment after Cubase has noted what came before.
    enum class Back { Plugin, SideChain, Modulation, Curves };
    edit::Progress turnBack(uint64_t channel, int turn)
    {
        using S = edit::Progress::Status;
        if (!turn) back_ = Back::Plugin, curvesBack_ = false;
        if (back_ != Back::Plugin && !noted()) return { S::Working, saying(true) };
        const std::optional<host::Slot> now = back_ == Back::Plugin ? std::nullopt : host::readSlot(channel, plug_->slot);
        const bool there = now && now->identity == was_.identity;
        switch (back_) {
        case Back::Plugin:
            if (const edit::Progress p = goBack(channel); p.status != S::Done || (side_.empty() && moves_.empty() && curves_.empty())) return p;
            back_ = Back::SideChain;
            side_.begin();
            moves_.begin();
            break;
        case Back::SideChain:
            if (there && !side_.empty() && !side_.write(channel, plug_->slot)) break;
            back_ = Back::Modulation;
            break;
        case Back::Modulation:
            if (there && !moves_.empty() && !moves_.write()) break;
            if (curves_.empty()) return { S::Done, {} };
            back_ = Back::Curves;
            break;
        case Back::Curves:
            curvesBack_ = there && curves_.write(plug_->track->handle, now->device, say("Put back: {0}", was_.name));
            return { S::Done, {} };
        }
        return { S::Working, saying(true) };
    }
    // Why not all of it is back, and what of the old plug-in no load brings.
    Words backBut() const
    {
        Words missed = was_.lostForGood;
        if (!side_.missed().empty()) missed = missed.empty() ? side_.missed() : say(texts::kComma, missed, side_.missed());
        if (!moves_.missed().empty()) missed = missed.empty() ? moves_.missed() : say(texts::kComma, missed, moves_.missed());
        if (was_.automated && !curvesBack_) missed = missed.empty() ? say("its automation") : say(texts::kComma, missed, say("its automation"));
        if (missed.empty()) return why_;
        const Words rest = say("{0} is back in its place, but not {1}", was_.name, missed);
        return why_.empty() ? rest : say(texts::kPair, why_, rest);
    }
    edit::Progress goBack(uint64_t channel)
    {
        const std::optional<host::Slot> now = host::readSlot(channel, plug_->slot);
        if (!now) return { edit::Progress::Status::Nothing, say("the track has no such slot") };
        if (!over_ && !goesBackFrom(*now)) return { edit::Progress::Status::Nothing, changedSlot(*now) };
        const host::ChainWritten w = change(channel, now->device, false);
        if (w.how != host::ChainWritten::How::NotNow && w.how != host::ChainWritten::How::Refused) note(w);
        why_ = w.how == host::ChainWritten::How::NotNow ? Words() : w.why;
        return progressOf(w);
    }

    const PlugRef plug_;
    const host::Slot old_;
    const SoundRef sound_;
    const SlotChange::Start start_;
    SoundWriting writing_;
    host::Slot was_;                        // what the write found
    host::KeptState kept_, left_;           // the settings of that one, and of the new one as this step left it
    uint64_t bare_ = 0;                     // the old one is there again as this device, but did not take its settings
    int same_ = 0, reads_ = 0;              // how often left_ was the same, and was read
    bool over_ = false;                     // the put back takes what he has put or set there too
    KeptCurves curves_;                     // of the plug-in the write has taken out
    KeptSideChain side_;                    // ... and what went into it
    KeptModulation moves_;                  // ... and what moved it, or it moved
    Back back_ = Back::Plugin;              // what the next turn of a put back does
    bool curvesBack_ = false;
    bool loaded_ = false;                   // the plug-in is there, its sound comes in the next turn
    Words why_;
};

} // namespace

std::unique_ptr<edit::Step> slotStep(SlotChange change) { return std::make_unique<SlotStep>(std::move(change)); }

} // namespace cunductor::requests
