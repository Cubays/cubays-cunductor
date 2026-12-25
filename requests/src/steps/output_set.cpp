// {"kind":"output.set","track":"t-..","to":"Drums"}
#include "cunductor/texts.h"
#include "chain_step.h"
#include "list.h"
#include "route.h"

namespace cunductor::requests {
namespace {

class OutputStep final : public ChainStep {
public:
    OutputStep(ThingRef track, RouteMeant to, std::optional<host::Destination> seen, edit::Description what)
        : ChainStep(std::move(what)), track_(std::move(track)), made_(std::move(to.made)), want_(std::move(*to.to)), seen_(std::move(seen)) {}

    edit::Check check() override
    {
        if (!track_->handle) return notYet(*track_, say("the output of the new track"));
        if (made_ && !made_->handle) return notYet(*made_, say("whether the track can go to the new one"));
        if (const Words other = otherTrack(*track_); !other.empty()) return changed(other);
        const auto now = host::outputOf(channelNow(*track_));
        if (!now) return refuses(say("the track has no output that can be read now"));
        if (seen_ && !host::sameDestination(*now, *seen_)) return { edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} };
        if (made_)
            if (const edit::Progress p = offeredTo(channelNow(*track_), -1, want_, made_.get()); p.status == edit::Progress::Status::Nothing) return refuses(p.detail);
        return checkOf(host::writeOutput(channelNow(*track_), want_, true));
    }
    std::optional<bool> there() override
    {
        const auto now = host::outputOf(channelNow(*track_));
        if (!now || host::sameDestination(*now, was_)) return false;
        return host::sameDestination(*now, want_) ? std::optional(true) : std::nullopt;
    }
    edit::Check checkPutBack(bool over) override
    {
        const auto now = host::outputOf(channelNow(*track_));
        if (!now || host::sameDestination(*now, was_)) return nothingThere();
        if (host::sameDestination(*now, want_)) return checkOf(host::writeOutput(channelNow(*track_), was_, true));
        return withHis(!over ? edit::Check{ edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} } : checkOf(host::writeOutput(channelNow(*track_), was_, true)), { routeName(*now), {} });
    }

protected:
    edit::Progress go(bool back, int) override
    {
        const uint64_t channel = channelNow(*track_);
        if (!back) {
            const auto now = host::outputOf(channel);
            if (!now) return { edit::Progress::Status::Nothing, say("the track has no output that can be read now") };
            if (!seen_ || made_)
                if (const edit::Progress p = offeredTo(channel, -1, want_, made_.get()); p.status != edit::Progress::Status::Working) return p;
            was_ = *now;
        }
        return progressOf(host::writeOutput(channel, back ? was_ : want_));
    }
    std::optional<edit::Reading> read(bool back) override
    {
        const auto now = host::outputOf(channelNow(*track_));
        if (!now) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, {} };
        return edit::Reading{ host::sameDestination(*now, back ? was_ : want_) ? edit::Result::Applied : edit::Result::NotConfirmed, edit::Value{ routeName(*now), {} }, {} };
    }

private:
    const ThingRef track_, made_;           // the second: where it goes, when this task makes that
    host::Destination want_;
    const std::optional<host::Destination> seen_;
    host::Destination was_;
};

} // namespace

MadeStep outputSet(const Json& args, TaskDraft& draft)
{
    const std::string &on = args["track"].str(), &to = args["to"].str();
    if (on.empty() || to.empty()) return noStep("bad_step", "It needs \"track\" and \"to\".");
    if (const std::string why = cannotChain(); !why.empty()) return noStep("unavailable", why);
    const Meant track = trackMeant(on, draft);
    if (!track.thing) return noStep(track.reason, track.why);
    const ThingRef& t = track.thing;
    const auto now = t->made ? std::nullopt : host::outputOf(channelNow(*t));
    if (t->made ? !kindOf(t->type)->signal : !now) return noStep("no_output", lacks(*t, "output to choose"));
    RouteMeant r = routeMeant(to, *t, -1, draft);
    if (!r.to) {
        MadeStep none = noStep(r.reason, r.why);
        none.choices = std::move(r.choices);
        return none;
    }
    if (!draft.claim("output " + keyOf(t))) return noStep("twice", "An earlier step of this task sets the output of this track already.");
    if (now && !r.made && host::sameDestination(*now, *r.to)) return noStep("no_change", "The track goes to \"" + routeName(*now) + "\" already.");
    edit::Description d;
    d.replaces = !t->made;
    d.noun = say("output");
    d.target = { t->label, say("Output") };
    if (now) d.old.text = routeName(*now);
    d.wanted.text = routeName(*r.to);
    d.needs = needsOf(*t, r.made.get());
    draft.touches(t);
    return { std::make_unique<OutputStep>(t, std::move(r), now, std::move(d)), {}, {}, {}, {}, {}, {} };
}

} // namespace cunductor::requests
