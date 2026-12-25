#include "event_thing.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "cunductor/counted.h"
#include "cunductor/host.h"
#include "cunductor/messages.h"
#include "cunductor/song_track.h"
#include "cunductor/texts.h"
#include "event_tempo.h"
#include "list.h"
#include "names.h"

namespace cunductor::requests {
namespace {

bool near(double a, double b, double by = 1e-3) { return std::fabs(a - b) < by; }

bool isOneOf(const std::weak_ptr<Thing>& partner, uint64_t id)
{
    const ThingRef p = partner.lock();
    if (!p) return !id;
    if (!id) return false;
    return p->handle == id || std::any_of(p->audio->states.begin(), p->audio->states.end(), [&](const Audio::State& s) { return s.ids.contains(id); });
}

// One field of it is as in the state. The length and what is played of the clip are counted without the stretch, which is a field of
// its own; the fades of a crossfade follow the overlap. exactly: in quarter notes and in seconds, not only in what another tempo leaves
// of a place and a length.
bool isAs(const host::AudioEvent& now, const Audio::State& s, unsigned field, bool exactly = false)
{
    const host::AudioEvent& is = s.is;
    switch (field) {
    case kPlace: {
        const bool quarter = near(now.start, is.start), second = near(now.startSeconds, is.startSeconds);
        return exactly ? quarter && second : quarter || second;
    }
    case kTrack: return !s.track || now.track == s.track->handle;
    case kLength: {
        const bool quarters = near(now.end - now.start, is.end - is.start), seconds = near(now.seconds() / now.stretch, is.seconds() / is.stretch);
        return (exactly ? quarters && seconds : quarters || seconds) && (now.musical || now.isPart || near(now.offset / now.stretch, is.offset / is.stretch));
    }
    case kVolume: return near(now.volume, is.volume, 0.02);
    case kFadeIn: return now.crossedBefore || is.crossedBefore || s.before.lock() || near(now.fadeIn, is.fadeIn);
    case kFadeOut: return now.crossedAfter || is.crossedAfter || s.after.lock() || near(now.fadeOut, is.fadeOut);
    case kPitch: return near(now.pitch, is.pitch, 0.01);
    case kStretch: return near(now.stretch / is.stretch, 1);
    case kMute: return now.muted == is.muted;
    case kName: return host::isCalled(now, is.name);
    case kCrossfade: return is.crossedAfter ? now.crossedAfter == is.crossedAfter : isOneOf(s.after, now.crossedAfter);
    }
    return true;
}

bool hadId(const Audio::State& s, uint64_t id) { return s.ids.empty() || s.ids.contains(id); }

std::string number(const char* form, double v)
{
    char text[40];
    snprintf(text, sizeof text, form, v);
    return text;
}

} // namespace

ThingRef eventThing(uint64_t event, TaskDraft& draft)
{
    {
        const ThingRef& known = draft.existing(Thing::Kind::Event, event);
        if (known) return known;
    }
    const std::optional<host::AudioEvent> now = host::readEvent(event);
    const Meant track = now ? trackMeant(host::trackId(now->track), draft) : Meant{};
    if (!track.thing) return nullptr;
    auto t = std::make_shared<Thing>();
    t->kind = Thing::Kind::Event;
    t->handle = event;
    t->visit = host::visit();
    t->name = t->label = now->name;
    t->track = track.thing;
    t->audio = std::make_shared<Audio>();
    t->audio->clip = host::clipOf(event).value_or(host::AudioClip{});
    draft.existing(Thing::Kind::Event, event) = t;          // before its partners, which ask for it
    draft.events->push_back(t);
    Audio::State first{ -1, *now, track.thing, {}, {}, { event } };
    first.is.crossedBefore = first.is.crossedAfter = 0;
    if (now->crossedBefore) first.before = eventThing(now->crossedBefore, draft);
    if (now->crossedAfter) first.after = eventThing(now->crossedAfter, draft);
    t->audio->states.push_back(std::move(first));
    return t;
}

Meant eventMeant(const std::string& ref, TaskDraft& draft)
{
    const auto deleted = [] { return Meant{ nullptr, "deleted_before", "An earlier step of this task deletes this audio event, or the track it is on." }; };
    if (ref.starts_with('$')) {
        const ThingRef t = draft.named(ref);
        if (!t) return { nullptr, "unknown_name", "No earlier step of this task makes something with \"as\": \"" + ref + "\"." };
        if (t->kind != Thing::Kind::Event) return { nullptr, "wrong_kind", '"' + ref + "\" is a " + (t->kind == Thing::Kind::Track ? "track" : "MIDI part") + ". Here goes an audio event; an audio.import names its one with \"event_as\"." };
        return t->audio->deleted ? deleted() : Meant{ t, "", {} };
    }
    uint64_t event = 0;
    switch (host::findEvent(ref, event)) {
    case host::Found::Yes: break;
    case host::Found::UnknownId: return { nullptr, code::unknownId, "There is no audio event with that id." };
    case host::Found::OldId: return { nullptr, code::oldId, "The id of the audio event is from before a project switch or a reload." };
    default: return { nullptr, code::gone, "The audio event is not in the project any more." };
    }
    if (const auto now = host::readEvent(event); now && draft.deletedTracks.count(now->track)) return deleted();
    if (draft.hidden.count(event)) return { nullptr, "other_version", "An earlier step of this task switches the track of this audio event to another version, and it is not in that one." };
    const ThingRef t = eventThing(event, draft);
    catchUpWithTempo(draft);
    if (!t) return { nullptr, code::gone, "The audio event is not in the project any more." };
    return t->audio->deleted ? deleted() : Meant{ t, "", {} };
}

ThingRef newEvent(Audio::State is, TaskDraft& draft)
{
    auto t = std::make_shared<Thing>();
    t->kind = Thing::Kind::Event;
    t->made = true;
    t->step = draft.step;
    t->name = t->label = is.is.name;
    t->track = is.track;
    t->audio = std::make_shared<Audio>();
    is.step = (int)draft.step;
    is.is.id = 0;
    is.ids.clear();
    t->audio->states.push_back(std::move(is));
    t->audio->steps = { draft.step };
    t->audio->root = draft.step;
    draft.events->push_back(t);
    return t;
}

Audio::State& nextState(const ThingRef& event, TaskDraft& draft)
{
    Audio& a = *event->audio;
    if (a.last().step != (int)draft.step) {
        a.states.push_back(a.last());
        a.states.back().step = (int)draft.step;
        a.states.back().ids.clear();
    }
    need(a.steps, draft.step);
    return a.states.back();
}

void need(std::vector<size_t>& all, size_t step)
{
    if (std::find(all.begin(), all.end(), step) == all.end()) all.push_back(step);
}
std::vector<size_t> needsFor(const Thing& event)
{
    std::vector<size_t> all;
    if (event.audio->root) all.push_back(*event.audio->root);
    if (const ThingRef& track = event.audio->last().track; track->made) need(all, track->step);
    return all;
}
std::vector<size_t> needsToRemake(const Thing& event)
{
    std::vector<size_t> all = event.audio->steps;
    for (size_t s : needsFor(event)) need(all, s);
    return all;
}

std::optional<host::AudioEvent> readNow(Thing& event)
{
    if (!atHand(event)) return std::nullopt;
    return host::readEvent(event.handle);
}

bool deletedByUs(const Thing& event)
{
    const Audio& a = *event.audio;
    return a.takenOut && (!a.madeStill || a.madeStill());
}

const Audio::State& stateOf(const Thing& event, int step, bool there)
{
    const std::vector<Audio::State>& all = event.audio->states;
    size_t i = 0;
    for (size_t n = 0; n < all.size(); ++n)
        if (there ? all[n].step <= step : all[n].step < step) i = n;
    return all[i];
}

void arrive(Thing& event, int step, bool there)
{
    Audio& a = *event.audio;
    a.at = (size_t)(&stateOf(event, step, there) - a.states.data());
    if (event.handle) a.states[a.at].ids.insert(event.handle);
    event.track = a.states[a.at].track;
}

void arriveAll(const std::vector<ThingRef>& events, int step, bool there)
{
    for (const ThingRef& t : events)
        if (std::any_of(t->audio->states.begin(), t->audio->states.end(), [&](const Audio::State& s) { return s.step == step; })) arrive(*t, step, there);
}

bool isAsIn(const Thing& event, const host::AudioEvent& now, unsigned fields, int step, bool after)
{
    const Audio& a = *event.audio;
    const Audio::State& last = a.states[a.at];
    for (unsigned field = 1; field < kAll; field <<= 1) {
        if (!(fields & field)) continue;
        // Behind a tempo step one state can have the quarter note and another one the second.
        const bool exactly = std::any_of(a.states.begin(), a.states.end(), [&](const Audio::State& s) { return hadId(s, event.handle) && isAs(now, s, field, true); });
        // Two states can be alike in it: then the one it was last brought into counts.
        if (hadId(last, event.handle) && isAs(now, last, field, exactly)) {
            if ((last.step >= step) != after) return false;
            continue;
        }
        if (std::none_of(a.states.begin(), a.states.end(), [&](const Audio::State& s) { return (s.step >= step) == after && hadId(s, event.handle) && isAs(now, s, field, exactly); })) return false;
    }
    return true;
}

Words otherEvent(Thing& event)
{
    const std::optional<host::AudioEvent> now = readNow(event);
    const Words what = say("the audio \"{0}\"", event.name);
    if (!now) return say("{0} is not in the project any more", what);
    const Audio::State& is = event.audio->states[event.audio->at];
    if (!isAs(*now, is, kTrack)) return say("{0} is on another track now", what);
    if (!isAs(*now, is, kName)) return say("{0} is called \"{1}\" now", what, now->name);
    if (!isAs(*now, is, kPlace) || !isAs(*now, is, kLength) || !isAs(*now, is, kStretch)) return say("{0} was moved or resized", what);
    return otherTrack(*event.track);
}

std::string insideOf(uint64_t part)
{
    std::string all;
    const std::optional<host::AudioEvent> whole = host::readEvent(part);
    for (const host::AudioEvent& e : host::eventsIn(part)) {
        for (const double v : { whole ? e.startSeconds - whole->startSeconds : 0, e.seconds(), e.offset, e.volume, e.fadeIn, e.fadeOut, e.pitch, e.stretch }) all += number("%.3f ", v + 0.0);
        all += (e.muted ? "muted " : "") + e.name + '\n';
    }
    return all;
}

void remember(Thing& event)
{
    Audio& a = *event.audio;
    a.left.reset();
    if (const std::optional<host::AudioEvent> now = readNow(event)) {
        a.left = Audio::State{ a.last().step, *now, a.last().track, {}, {}, { event.handle } };
        a.leftInside = insideOf(event.handle);
    }
}

void changedSince(Thing& event, Since& since)
{
    const std::optional<host::AudioEvent> now = readNow(event);
    if (!now) return;
    const Audio& a = *event.audio;
    const auto left = [&](unsigned field) {
        return (a.left && isAs(*now, *a.left, field)) || std::any_of(a.states.begin(), a.states.end(), [&](const Audio::State& s) { return hadId(s, event.handle) && isAs(*now, s, field); });
    };
    if (!left(kPlace) || !left(kTrack) || !left(kLength) || !left(kStretch)) since.was(say("{0} was moved or resized", say("the audio")));
    bool same = now->isPart ? insideOf(event.handle) == a.leftInside || !a.left : true;
    for (unsigned field : { kVolume, kFadeIn, kFadeOut, kPitch, kMute, kName }) same &= left(field);
    if (!same || (now->volumeCurve && a.left && !a.left->is.volumeCurve)) since.was(say("the audio was changed"));
}

Words textOf(const host::AudioEvent& e, const Thing& track, unsigned fields, host::Bars& bars)
{
    Words all;
    const auto add = [&](const Words& one) { all = all.empty() ? one : say(texts::kPair, all, one); };
    if (fields & kTrack) add(track.label);
    if (fields & (kPlace | kLength | kStretch)) add(barsOf(e.start, e.end, bars));
    if (fields & kStretch) add(say("stretch {0}", number("%.4g%%", e.stretch * 100)));
    if (fields & kVolume) add(say("volume {0}", e.volume <= host::kSilence ? "-oo" : number("%.2f dB", e.volume)));
    if (fields & kFadeIn) add(say("fade in {0}", number("%.2f s", e.fadeIn)));
    if (fields & kFadeOut) add(say("fade out {0}", number("%.2f s", e.fadeOut)));
    if (fields & kPitch) add(say("pitch {0}", number("%+.4g", e.pitch)));
    if (fields & kMute) add(e.muted ? say("muted") : say("not muted"));
    if (fields & kName) add('"' + e.name + '"');
    if (fields & kCrossfade) add(e.crossedAfter ? say("crossfade {0}", number("%.2f s", e.fadeOut)) : say("no crossfade"));
    return all;
}

std::string placeText(double place, host::Bars& bars)
{
    const std::optional<host::Bar> bar = bars.around(place);
    return bar ? '[' + std::to_string(bar->number) + ", " + number("%.6g", std::max(1.0, bar->beatAt(place))) + ']' : "the start of the project";
}

} // namespace cunductor::requests
