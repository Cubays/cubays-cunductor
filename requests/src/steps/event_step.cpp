#include "event_step.h"

#include <algorithm>
#include <cmath>

#include "cunductor/song_track.h"
#include "cunductor/texts.h"
#include "event_pieces.h"
#include "event_plan.h"
#include "event_tempo.h"
#include "old_and_new.h"

namespace cunductor::requests {
namespace {

bool near(double a, double b) { return std::fabs(a - b) < 1e-3; }
Words what() { return say("the audio"); }

// The place `seconds`, and exactly `known` when that is where it is.
double placeOr(double seconds, double known)
{
    const double at = host::placeAt(std::max(0.0, seconds)).value_or(known);
    return near(at, known) ? known : at;
}

// So that it plays the same piece of its clip as in `to`, where it lies now.
host::Outcome pieceOf(Thing& event, const Audio::State& from, const Audio::State& to)
{
    const std::optional<host::AudioEvent> now = readNow(event);
    if (!now) return { false, say("{0} is not in the project any more", what()) };
    const double by = now->stretch / to.is.stretch;
    const double left = now->isPart ? to.is.startSeconds - from.is.startSeconds : to.is.offset * by - now->offset;     // of a part nobody can tell
    const double start = now->startSeconds + left, end = start + to.is.seconds() * by;
    host::EventChange c;
    c.start = placeOr(start, to.is.start), c.end = placeOr(end, to.is.end);
    if (near(*c.start, now->start)) c.start.reset();
    if (near(*c.end, now->end)) c.end.reset();
    return c.start || c.end ? host::changeEvent(event.handle, c) : host::Outcome{ true };
}

// A fade that changed along with something else has its old length again; one he has changed since stays.
void oldFades(Thing& event, const Audio::State& from, const Audio::State& to, unsigned fields, host::EventChange& c)
{
    const std::optional<host::AudioEvent> now = readNow(event);
    if (!now || now->isPart) return;
    double in = now->fadeIn, out = now->fadeOut;
    if (!now->crossedBefore && !near(in, to.is.fadeIn) && ((fields & kFadeIn) || near(in, from.is.fadeIn) || from.before.lock())) in = to.is.fadeIn;
    if (!now->crossedAfter && !near(out, to.is.fadeOut) && ((fields & kFadeOut) || near(out, from.is.fadeOut) || from.after.lock())) out = to.is.fadeOut;
    in = std::min(in, now->seconds());
    out = std::min(out, now->seconds() - in);
    if (!now->crossedBefore && in != now->fadeIn) c.fadeIn = in;
    if (!now->crossedAfter && out != now->fadeOut) c.fadeOut = out;
}

struct Bring {
    ThingRef event, partner;                // of a crossfade: the one after it
    unsigned fields;
    int step;
    bool rests;

    // What the step does, or what puts it back.
    host::Outcome operator()(bool there) const
    {
        Thing& e = *event;
        const Audio::State &to = stateOf(e, step, there), &from = stateOf(e, step, !there);
        if (const std::vector<host::AudioEvent> pieces = there ? std::vector<host::AudioEvent>() : piecesOf(e); !pieces.empty()) return changePieces(e, pieces, to, fields);
        if (!readNow(e)) return { false, say("{0} is not in the project any more", what()) };
        if (there && (rests || (fields & (kPlace | kTrack | kLength | kStretch | kCrossfade))))
            for (const ThingRef& t : { event, partner })
                if (const Words why = t ? whyNotAsPlanned(*t, rests) : Words(); !why.empty()) return { false, why };
        host::Outcome o{ true };
        if (fields & kStretch) o = host::stretchEvent(e.handle, to.is.stretch);
        if (o.ok && (fields & kLength)) o = pieceOf(e, from, to);
        if (o.ok && (fields & (kPlace | kTrack))) o = go(to);
        if (!o.ok) return o;
        if (there && to.is.isPart && (fields & (kPlace | kTrack))) seeWhereTheyAre({ event }, step, false);
        host::EventChange c;
        if (fields & kVolume) c.volume = to.is.volume;
        if (fields & kPitch) c.pitch = to.is.pitch;
        if (fields & kMute) c.muted = to.is.muted;
        if (fields & kName) c.name = to.is.ownName ? to.is.name : std::string();
        if (there) {
            if (fields & kFadeIn) c.fadeIn = to.is.fadeIn;
            if (fields & kFadeOut) c.fadeOut = to.is.fadeOut;
        } else {
            if (fields & kCrossfade) o = crossed(to);
            if (o.ok) o = crossfadeAgain(e, to);
            if (!o.ok) return o;
            oldFades(e, from, to, fields, c);
        }
        if (c.volume || c.pitch || c.muted || c.name || c.fadeIn || c.fadeOut) o = host::changeEvent(e.handle, c);
        return o.ok && there && (fields & kCrossfade) ? crossed(to) : o;
    }

private:
    host::Outcome go(const Audio::State& to) const
    {
        const std::optional<host::AudioEvent> now = readNow(*event);
        const double start = !(fields & kPlace) ? now->start : to.linear ? placeOr(to.is.startSeconds, to.is.start) : to.is.start;
        if ((fields & kTrack) && now->track != to.track->handle) {
            if (!atHand(*to.track)) return { false, notFoundAgain(say("the track")) };
            uint64_t moved = 0;
            const host::Outcome o = host::eventToTrack(event->handle, to.track->handle, start, moved);
            if (o.ok) event->handle = moved;
            return o;
        }
        return near(now->start, start) ? host::Outcome{ true } : host::moveEvent(event->handle, start - now->start);
    }
    host::Outcome crossed(const Audio::State& to) const
    {
        const std::optional<host::AudioEvent> first = readNow(*event), second = readNow(*partner);
        if (!first || !second) return { true };
        const bool on = to.after.lock() == partner;
        if ((first->crossedAfter == second->id) == on) return { true };
        if (on) return host::crossfade(first->id, second->id, true);
        if (const host::Outcome o = host::crossfade(first->id, second->id, false); !o.ok) return o;
        host::EventChange c;
        oldFades(*partner, stateOf(*partner, step, true), stateOf(*partner, step, false), 0, c);
        return c.fadeIn && stateOf(*event, step, true).after.lock() == partner ? host::changeEvent(partner->handle, c) : host::Outcome{ true };
    }
};

} // namespace

bool canCross(const host::AudioEvent& a, const host::AudioEvent& b)
{
    const double over = a.endSeconds - b.startSeconds;
    return a.track == b.track && !a.locked && !b.locked && over >= kShortest && a.startSeconds <= b.startSeconds && a.endSeconds <= b.endSeconds && a.fadeIn + over <= a.seconds() && over + b.fadeOut <= b.seconds();
}

host::Outcome crossfadeAgain(Thing& event, const Audio::State& is)
{
    const auto again = [](Thing& first, Thing& second) -> host::Outcome {
        const std::optional<host::AudioEvent> a = readNow(first), b = readNow(second);
        if (!a || !b || a->crossedAfter || b->crossedBefore || !canCross(*a, *b)) return { true };
        return host::crossfade(a->id, b->id, true);
    };
    if (const ThingRef after = is.after.lock())
        if (const host::Outcome o = again(event, *after); !o.ok) return o;
    if (const ThingRef before = is.before.lock()) return again(*before, event);
    return { true };
}

Words crossfadeMissing(Thing& event, const Audio::State& is)
{
    const std::optional<host::AudioEvent> now = readNow(event);
    return now && ((is.before.lock() && !now->crossedBefore) || (is.after.lock() && !now->crossedAfter)) ? say("the crossfade") : Words();
}

Json backAs(Thing& event, int step)
{
    const std::set<uint64_t>& before = stateOf(event, step, false).ids;
    const bool back = readNow(event) && before.contains(event.handle);
    return back ? Json::object().set("event", host::eventId(event.handle)) : Json::object();
}

MadeStep eventStep(const ThingRef& e, unsigned fields, edit::Description shown, TaskDraft& draft, bool rests)
{
    const int step = (int)draft.step;
    const Audio::State &from = stateOf(*e, step, false), &to = stateOf(*e, step, true);
    const ThingRef partner = fields & kCrossfade ? to.after.lock() ? to.after.lock() : from.after.lock() : nullptr;

    OldAndNew v;
    v.thing = e;
    v.shown = std::move(shown);
    v.shown.noun = say("audio event");
    v.shown.target = { from.track->label, e->label };
    const auto in = [&](const Audio::State& s) {
        host::AudioEvent is = s.is;
        is.crossedAfter = s.after.lock() ? 1 : 0;
        return textOf(is, *s.track, fields, draft.bars);
    };
    v.shown.old.text = in(from);
    v.shown.wanted.text = in(to);
    for (size_t s : needsFor(*e))
        if ((int)s != step) need(v.shown.needs, s);
    if (from.track->made) need(v.shown.needs, from.track->step);
    if (partner)
        for (size_t s : needsFor(*partner)) need(v.shown.needs, s);
    v.other = fields & (kPlace | kTrack | kLength | kStretch) ? say("{0} was moved or resized", what()) : say("the audio was changed");
    v.shows = [e, fields] {
        host::Bars bars;
        std::optional<host::AudioEvent> now = readNow(*e);
        if (const std::vector<host::AudioEvent> pieces = piecesOf(*e); !pieces.empty()) now = pieces.front();
        const std::optional<host::Track> track = now ? host::readTrack(now->track) : std::nullopt;
        Thing on;
        on.label = track ? track->name : std::string();
        return now ? textOf(*now, on, fields, bars) : Words();
    };
    v.set = Bring{ e, partner, fields, step, rests };
    // The partner of a crossfade is changed along with it. All of them are there as long as the step is.
    v.known = [all = draft.events, step](bool there) { arriveAll(*all, step, there); };
    v.now = [e, fields, step] {
        const std::optional<host::AudioEvent> now = readNow(*e);
        if (!now && deletedByUs(*e)) return OldAndNew::Now::New;
        if (!now) return piecesNow(*e, piecesOf(*e), fields, step);
        return isAsIn(*e, *now, fields, step, true) ? OldAndNew::Now::New : isAsIn(*e, *now, fields, step, false) ? OldAndNew::Now::Old : OldAndNew::Now::Other;
    };
    v.inTheWay = [e, fields]() -> Words {
        const std::vector<host::AudioEvent> pieces = piecesOf(*e);
        if (std::any_of(pieces.begin(), pieces.end(), [](const host::AudioEvent& p) { return p.locked; })) return say("{0} is locked in Cubase", what());
        return pieces.empty() || !(fields & ~kOnPieces) ? Words() : say("the audio was cut");
    };
    v.missing = [e, step] { return crossfadeMissing(*e, stateOf(*e, step, false)); };
    draft.touches(e);
    if (partner) draft.touches(partner);
    return { oldAndNew(std::move(v), draft.edit()), {}, [e] { return atHand(*e) ? host::eventId(e->handle) : std::string(); }, {}, {}, {}, {} };
}

} // namespace cunductor::requests
