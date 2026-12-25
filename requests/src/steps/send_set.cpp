// {"kind":"send.set","track":"t-..","to":"FX 1-Reverb","level":"-12 dB"}      also "send":2, "on":true, "pre":false
#include <algorithm>
#include <cmath>

#include "cunductor/counted.h"
#include "cunductor/texts.h"
#include "chain_step.h"
#include "cunductor/mixer.h"
#include "curve_read.h"
#include "list.h"
#include "route.h"
#include "under_curve.h"

namespace cunductor::requests {
namespace {

constexpr int kSendsOfNew = 8;              // of a track that is still to be made: as many as Cubase gives every channel

using host::Send;
using host::SendChange;

bool sameLevel(double a, double b) { return std::fabs(a - b) < 0.002; }

Words textOf(const Send& s)
{
    if (s.to.kind == host::Destination::Kind::None) return say("empty");
    Words text = say(texts::kPair, s.to.name, s.text);
    if (!s.on) text = say(texts::kPair, text, say("off"));
    return s.pre ? say(texts::kPair, text, say("before the fader")) : text;
}

// A curve moves the level or the switch that is to be set.
bool moved(uint64_t track, int number, bool level, bool on)
{
    return (level && curveMoves({ host::CurveKind::SendLevel, track, 0, number })) || (on && curveMoves({ host::CurveKind::SendOn, track, 0, number }));
}

// `s` agrees with what `c` asks for.
bool holds(const Send& s, const SendChange& c)
{
    return (!c.to || host::sameDestination(s.to, *c.to)) && (!c.level || sameLevel(s.level, *c.level)) && (!c.on || s.on == *c.on) && (!c.pre || s.pre == *c.pre);
}
// The same values of another state of it.
SendChange valuesOf(const Send& s, const SendChange& which)
{
    SendChange c;
    if (which.to) c.to = s.to;
    if (which.level) c.level = s.level;
    if (which.on) c.on = s.on;
    if (which.pre) c.pre = s.pre;
    return c;
}

class SendStep final : public ChainStep {
public:
    SendStep(ThingRef track, ThingRef made, int number, SendChange want, std::optional<Send> seen, edit::Description what)
        : ChainStep(std::move(what)), track_(std::move(track)), made_(std::move(made)), number_(number), want_(std::move(want)), seen_(std::move(seen)) {}

    edit::Check check() override
    {
        if (!track_->handle) return notYet(*track_, say("the sends of the new track"));
        if (made_ && !made_->handle) return notYet(*made_, say("whether the track can be sent to the new one"));
        if (const Words other = otherTrack(*track_); !other.empty()) return changed(other);
        const std::optional<Send> now = host::readSend(channelNow(*track_), number_);
        if (!now) return refuses(say("the track has no such send"));
        if (seen_ && !holds(*now, valuesOf(*seen_, want_))) return { edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} };
        if (moved(track_->handle, number_, want_.level.has_value(), want_.on.has_value())) return refuses(say("a curve moves this send now"));
        if (made_)
            if (const edit::Progress p = offeredTo(channelNow(*track_), number_, *want_.to, made_.get()); p.status == edit::Progress::Status::Nothing) return refuses(p.detail);
        return checkOf(host::writeSend(channelNow(*track_), number_, want_, true));
    }

    std::optional<bool> there() override
    {
        const std::optional<Send> now = host::readSend(channelNow(*track_), number_);
        if (!now) return false;
        if (holds(*now, valuesOf(left_, want_))) return true;
        if (curve() != Curve::No) return std::nullopt;
        return holds(*now, valuesOf(was_, want_)) ? std::optional(false) : std::nullopt;
    }
    edit::Check checkPutBack(bool over) override
    {
        const std::optional<Send> now = host::readSend(channelNow(*track_), number_);
        if (!now) return nothingThere();
        if (curve() == Curve::Moves) return refuses(underCurve());
        // Of an empty send the level and the switches say nothing.
        const bool emptied = now->to.kind == host::Destination::Kind::None && was_.to.kind == host::Destination::Kind::None;
        if (emptied || holds(*now, valuesOf(was_, want_))) return nothingThere();
        if (holds(*now, valuesOf(left_, want_)) || holds(*now, asCurved(*now))) return checkOf(host::writeSend(channelNow(*track_), number_, back(), true));
        return withHis(!over ? edit::Check{ edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} } : checkOf(host::writeSend(channelNow(*track_), number_, back(), true)), { textOf(*now), {} });
    }

protected:
    edit::Progress go(bool isBack, int) override
    {
        const uint64_t channel = channelNow(*track_);
        if (!isBack) {
            const std::optional<Send> now = host::readSend(channel, number_);
            if (!now) return { edit::Progress::Status::Nothing, say("the track has no such send") };
            if ((!seen_ || made_) && want_.to)
                if (const edit::Progress p = offeredTo(channel, number_, *want_.to, made_.get()); p.status != edit::Progress::Status::Working) return p;
            was_ = left_ = *now;
        }
        return progressOf(host::writeSend(channel, number_, isBack ? back() : want_));
    }
    std::optional<edit::Reading> read(bool isBack) override
    {
        const std::optional<Send> now = host::readSend(channelNow(*track_), number_);
        if (!now) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, {} };
        const edit::Value shown{ textOf(*now), {} };
        if (isBack) return edit::Reading{ holds(*now, valuesOf(was_, want_)) ? edit::Result::Applied : edit::Result::DifferentValue, shown, {} };
        left_ = *now;
        if (holds(*now, want_)) return edit::Reading{ edit::Result::Applied, shown, {} };
        if (holds(*now, valuesOf(was_, want_))) return edit::Reading{ edit::Result::TakenBack, shown, say("Cubase has set it back, most likely automation") };
        return edit::Reading{ edit::Result::DifferentValue, shown, {} };
    }

private:
    Curve curve(host::CurveKind kind) const { return curveAt(ofChannel(kind, channelNow(*track_), number_)); }
    // Of what this step has set.
    Curve curve() const
    {
        return std::max(want_.level ? curve(host::CurveKind::SendLevel) : Curve::No, want_.on ? curve(host::CurveKind::SendOn) : Curve::No);
    }
    // As this step has left it, and where only a curve can have moved it since, as it is.
    SendChange asCurved(const Send& now) const
    {
        SendChange c = valuesOf(left_, want_);
        if (c.level && curve(host::CurveKind::SendLevel) == Curve::Rests) c.level = now.level;
        if (c.on && curve(host::CurveKind::SendOn) == Curve::Rests) c.on = now.on;
        return c;
    }
    // Another destination brings a level and switches of its own, so all of them go back with it. Without one it cannot be on.
    SendChange back() const
    {
        SendChange c = want_.to ? SendChange{ was_.to, was_.level, was_.on, was_.pre } : valuesOf(was_, want_);
        if (c.to && c.to->kind == host::Destination::Kind::None) c.on.reset();
        return c;
    }

    const ThingRef track_, made_;           // the second: where it goes, when this task makes that
    const int number_;
    SendChange want_;
    const std::optional<Send> seen_;
    Send was_, left_;
};

} // namespace

MadeStep sendSet(const Json& args, TaskDraft& draft)
{
    const std::string &on = args["track"].str(), &to = args["to"].str(), &level = args["level"].str();
    if (on.empty() || (to.empty() && level.empty() && !args["on"].isBool() && !args["pre"].isBool()) || !(args["send"].isNull() || args["send"].isInt()))
        return noStep("bad_step", "It needs \"track\" and at least one of \"to\", \"level\", \"on\" and \"pre\"; \"send\" is a number from 1.");
    if (const std::string why = cannotChain(); !why.empty()) return noStep("unavailable", why);
    const Meant track = trackMeant(on, draft);
    if (!track.thing) return noStep(track.reason, track.why);
    const ThingRef& t = track.thing;
    const uint64_t channel = t->made ? 0 : channelNow(*t);
    const int count = !t->made ? host::sendCount(channel) : kindOf(t->type)->signal ? kSendsOfNew : 0;
    if (!count) return noStep("no_sends", lacks(*t, "sends"));

    SendChange want;
    ThingRef made;                              // where it goes, when this task makes that
    if (!to.empty()) {
        RouteMeant r = routeMeant(to, *t, 0, draft);
        if (!r.to) {
            MadeStep none = noStep(r.reason, r.why);
            none.choices = std::move(r.choices);
            return none;
        }
        want.to = std::move(r.to);
        made = r.made;
    }
    const auto readAt = [&](int i) { return t->made ? std::optional<Send>(Send{ false, false, host::mixFromText(host::someOutput(), host::MixValue::Volume, "-oo").value_or(-255), 6.02, "-oo", {} }) : host::readSend(channel, i); };
    const auto keyAt = [&](int i) { return "send " + std::to_string(i) + ' ' + keyOf(t); };
    int number = -1;
    if (made && !draft.claim("send to " + keyOf(made) + " of " + keyOf(t))) return noStep("twice", "An earlier step of this task sets the send to \"" + want.to->name + "\" already.");
    if (args["send"].isInt()) {
        number = (int)std::clamp<int64_t>(args["send"].intOr(0), 0, count + 1) - 1;
        if (number < 0 || number >= count) return noStep("no_such_send", "The track has the sends 1 to " + std::to_string(count) + '.');
        if (!draft.claim(keyAt(number))) return noStep("twice", "An earlier step of this task sets this send already.");
    } else if (!want.to || want.to->kind == host::Destination::Kind::None) {
        return noStep("bad_step", "Say which send with \"send\": the numbers are in cunductor_project.");
    } else {
        // The one that goes there already, else the first empty one.
        for (int i = 0; i < count && number < 0 && !made; ++i)
            if (const auto s = readAt(i); s && host::sameDestination(s->to, *want.to)) number = i;
        if (number >= 0 && !draft.claim(keyAt(number))) return noStep("twice", "An earlier step of this task sets the send to \"" + want.to->name + "\" already.");
        for (int i = 0; i < count && number < 0; ++i)
            if (const auto s = readAt(i); s && s->to.kind == host::Destination::Kind::None && draft.claim(keyAt(i))) number = i;
        if (number < 0) return noStep("no_such_send", "All " + std::to_string(count) + " sends of the track are in use. Say which one to change with \"send\".");
    }
    const std::optional<Send> now = readAt(number);
    if (!now) return noStep("unreadable", "Cubase does not say what this send is set to.");
    if (!t->made && moved(t->handle, number, !level.empty(), args["on"].isBool())) return noStep("automation_holds", heldBy(draft, valueKey(t, level.empty() ? host::CurveKind::SendOn : host::CurveKind::SendLevel, number), "A curve moves this send."));

    if (!level.empty()) {
        want.level = host::mixFromText(host::someOutput(), host::MixValue::Volume, level);
        if (!want.level) return noStep("bad_value", "\"level\" is \"-12 dB\" or \"-oo\".");
        if (*want.level > now->max || (*want.level < -120 && *want.level > -255)) return noStep("out_of_range", "A send goes up to " + host::mixText(host::someOutput(), host::MixValue::Volume, now->max) + '.');
    }
    if (args["pre"].isBool()) want.pre = args["pre"].boolOr(false);
    if (args["on"].isBool()) want.on = args["on"].boolOr(false);
    const bool goes = (want.to ? *want.to : now->to).kind != host::Destination::Kind::None;
    if (!goes && !want.to) return noStep("empty_send", "This send goes nowhere yet. Say where with \"to\".");
    if (!goes) want.on.reset();
    else if (want.to && now->to.kind == host::Destination::Kind::None && !want.on) want.on = true;      // choosing where does not switch it on
    if (!t->made && !made && holds(*now, want)) {
        if (want.level)
            if (auto no = curveBefore(draft, valueKey(t, host::CurveKind::SendLevel, number))) return std::move(*no);
        if (want.on)
            if (auto no = curveBefore(draft, valueKey(t, host::CurveKind::SendOn, number))) return std::move(*no);
        if (want.level) draft.wants(valueKey(t, host::CurveKind::SendLevel, number));
        if (want.on) draft.wants(valueKey(t, host::CurveKind::SendOn, number));
        return noStep("no_change", "This send is set like that already: " + textOf(*now).en() + '.');
    }

    Send after = *now;
    if (want.to) after.to = *want.to;
    if (want.level) after.text = host::mixText(host::someOutput(), host::MixValue::Volume, after.level = *want.level);
    if (want.on) after.on = *want.on;
    if (want.pre) after.pre = *want.pre;
    if (want.level) draft.sets(valueKey(t, host::CurveKind::SendLevel, number));
    if (want.on) draft.sets(valueKey(t, host::CurveKind::SendOn, number));
    edit::Description d;
    d.replaces = !t->made;
    d.noun = say("send");
    d.target = { t->label, say("Send {0}", number + 1) };
    if (!t->made) d.old.text = textOf(*now);
    d.wanted.text = textOf(after);
    d.needs = needsOf(*t, made.get());
    draft.touches(t);
    return { std::make_unique<SendStep>(t, made, number, std::move(want), t->made ? std::nullopt : now, std::move(d)), {}, {}, {}, {}, {}, {} };
}

} // namespace cunductor::requests
