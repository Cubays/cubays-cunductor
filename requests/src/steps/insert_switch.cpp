// {"kind":"insert.bypass","plugin":"p-..","bypass":true}, {"kind":"insert.switch","plugin":"p-..","on":false}: the two switches of
// an insert slot. Bypassed, the plug-in goes on working and is not heard; switched off, it stays loaded and does nothing.
#include "cunductor/texts.h"
#include "chain_step.h"
#include "list.h"
#include "names.h"
#include "plug.h"

namespace cunductor::requests {
namespace {

Words word(bool on) { return on ? say("On") : say("Off"); }

class SwitchStep final : public ChainStep {
public:
    SwitchStep(PlugRef plug, host::InsertSwitch which, bool on, edit::Description what) : ChainStep(std::move(what)), plug_(std::move(plug)), which_(which), on_(on) {}

    edit::Check check() override
    {
        if (const Words other = otherTrack(*plug_->track); !other.empty()) return changed(other);
        deviceMeant(*plug_);
        const std::optional<bool> now = isOn();
        if (!now) return { edit::Check::Verdict::Refuse, edit::Refusal::PluginReplaced, {} };
        return *now == on_ ? edit::Check{ edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} } : goes();
    }
    std::optional<bool> there() override { return isOn() == on_; }
    bool lost() override { return !deviceNow(*plug_); }
    edit::Check checkPutBack(bool) override
    {
        if (lost()) return { edit::Check::Verdict::Refuse, edit::Refusal::PluginReplaced, {} };
        return isOn() == on_ ? goes() : nothingThere();
    }

protected:
    edit::Progress go(bool back, int) override
    {
        const bool done = atHand(*plug_->track) && host::turnInsert(plug_->track->handle, deviceNow(*plug_), which_, back ? !on_ : on_);
        return { done ? edit::Progress::Status::Done : edit::Progress::Status::Nothing, done ? Words() : say("the plug-in is not there any more") };
    }
    std::optional<edit::Reading> read(bool back) override
    {
        const std::optional<bool> now = isOn();
        if (!now) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, {} };
        return edit::Reading{ *now == (back ? !on_ : on_) ? edit::Result::Applied : edit::Result::TakenBack, edit::Value{ word(*now), {} }, {} };
    }

private:
    std::optional<bool> isOn()
    {
        const uint64_t channel = channelNow(*plug_->track), device = deviceNow(*plug_);
        const std::optional<int> slot = channel && device ? host::slotOf(channel, device) : std::nullopt;
        const std::optional<host::Slot> now = slot ? host::readSlot(channel, *slot) : std::nullopt;
        return now ? std::optional(which_ == host::InsertSwitch::Bypass ? now->bypassed : now->on) : std::nullopt;
    }

    const PlugRef plug_;
    const host::InsertSwitch which_;
    const bool on_;
};

MadeStep switchStep(const InsertMeant& insert, host::InsertSwitch which, bool on, const Words& noun, const Words& label, Json note)
{
    edit::Description d;
    d.replaces = true;
    d.noun = noun;
    d.target = { insert.plug->track->label, insert.label, label };
    d.old.text = word(!on);
    d.wanted.text = word(on);
    return { std::make_unique<SwitchStep>(insert.plug, which, on, std::move(d)), [plug = insert.plug] { showWindow(*plug); }, {}, {}, {}, {}, std::move(note) };
}

} // namespace

MadeStep insertBypass(const Json& args, TaskDraft& draft)
{
    if (args["plugin"].str().empty() || !args["bypass"].isBool()) return noStep("bad_step", "It needs \"plugin\" and \"bypass\", true or false.");
    if (const std::string why = cannotChain(); !why.empty()) return noStep("unavailable", why);
    const InsertMeant insert = insertMeant(args["plugin"].str(), draft);
    if (!insert.plug) return noStep(insert.reason, insert.why);
    const bool on = args["bypass"].boolOr(false);
    // Switched off, it is not heard whatever the bypass says.
    const bool off = !insert.now.on;
    if (insert.now.bypassed == on)
        return off ? noStep("insert_off", '"' + insert.now.name + "\" is switched off, so it is not heard: insert.switch puts it on. Its bypass, another switch, is " + (on ? "on" : "off") + " already.")
                   : noStep("no_change", '"' + insert.now.name + "\" is " + (on ? "bypassed" : "not bypassed") + " already.");
    Json note;
    if (off) note = Json::object().set("switched_off", "the insert is switched off: it is not heard, bypassed or not, until insert.switch puts it on");
    draft.touches(insert.plug->track);
    return switchStep(insert, host::InsertSwitch::Bypass, on, say("bypass switch"), say("Bypass"), std::move(note));
}

MadeStep insertSwitch(const Json& args, TaskDraft& draft)
{
    if (args["plugin"].str().empty() || !args["on"].isBool()) return noStep("bad_step", "It needs \"plugin\" and \"on\", true or false.");
    if (const std::string why = cannotChain(); !why.empty()) return noStep("unavailable", why);
    const InsertMeant insert = insertMeant(args["plugin"].str(), draft);
    if (!insert.plug) return noStep(insert.reason, insert.why);
    const bool on = args["on"].boolOr(true);
    if (insert.now.on == on) return noStep("no_change", '"' + insert.now.name + "\" is switched " + (on ? "on already." + std::string(insert.now.bypassed ? " It is bypassed: insert.bypass ends that." : "") : "off already."));
    Json note;
    if (on && insert.now.bypassed) note = Json::object().set("bypassed", "the insert is bypassed, another switch: it is not heard until insert.bypass ends that");
    draft.touches(insert.plug->track);
    return switchStep(insert, host::InsertSwitch::On, on, say("insert switch"), say("On/Off"), std::move(note));
}

} // namespace cunductor::requests
