#include "event_tempo.h"

#include <algorithm>
#include <cmath>

#include "cunductor/texts.h"
#include "event_plan.h"
#include "event_step.h"
#include "list.h"
#include "song_clock.h"

namespace cunductor::requests {
namespace {

bool near(double a, double b) { return std::fabs(a - b) < 1e-3; }

void move(Audio& a, int step, TaskDraft& draft)
{
    Audio::State s = a.last();
    host::AudioEvent& e = s.is;
    const std::optional<double> start = secondsAt(e.start, draft);
    if (!start) return;
    if (!s.linearAt) s.linearAt = { e.startSeconds, e.endSeconds };
    const double seconds = e.seconds();
    e.startSeconds = *start;
    if (e.keepsBeats()) {
        e.endSeconds = secondsAt(e.end, draft).value_or(*start + seconds);
        const double by = e.seconds() / seconds;
        e.fadeIn *= by, e.fadeOut *= by;
    } else e.endSeconds = *start + seconds, e.end = placeAt(e.endSeconds, draft).value_or(e.end);
    s.step = step;
    a.states.push_back(std::move(s));
}

// The event as it lies in the project, when that is where the state has it.
std::optional<host::AudioEvent> inPlace(Thing& event, const Audio::State& s)
{
    const std::optional<host::AudioEvent> now = readNow(event);
    return now && near(now->startSeconds, s.is.startSeconds) && near(now->endSeconds, s.is.endSeconds) ? now : std::nullopt;
}
// For each two that were crossfaded before the step, still lie so, and are not crossfaded over the same length now.
template <class Do>
void forLostCrossfades(const std::vector<ThingRef>& events, int step, Do what)
{
    for (const ThingRef& first : events) {
        const Audio::State& s = stateOf(*first, step, false);
        const ThingRef second = s.after.lock();
        const std::optional<host::AudioEvent> a = second ? inPlace(*first, s) : std::nullopt, b = a ? inPlace(*second, stateOf(*second, step, false)) : std::nullopt;
        if (b && !(a->crossedAfter == b->id && near(a->fadeOut, a->endSeconds - b->startSeconds))) what(*a, *b);
    }
}

} // namespace

void moveWithTempo(TaskDraft& draft)
{
    const std::vector<ThingRef> all = *draft.events;
    std::vector<ThingRef> moved;
    for (const ThingRef& t : all) {
        if (t->audio->deleted || t->audio->last().step >= (int)draft.step) continue;
        move(*t->audio, (int)draft.step, draft);
        moved.push_back(t);
    }
    const std::vector<std::vector<size_t>> steps = [&] {
        std::vector<std::vector<size_t>> s;
        for (const ThingRef& t : all) s.push_back(t->audio->steps);
        return s;
    }();
    // Cubase leaves the crossfades as they are until something on their track is edited, and then they follow.
    for (const ThingRef& t : moved) followCrossfades(t, draft);
    for (size_t i = 0; i < all.size(); ++i) all[i]->audio->steps = steps[i];        // it is no step of theirs: they go back without it
}

void catchUpWithTempo(TaskDraft& draft)
{
    const std::optional<size_t> tempo = tempoStep(draft);
    if (!tempo || *tempo == draft.step) return;
    const size_t now = std::exchange(draft.step, *tempo);
    moveWithTempo(draft);
    draft.step = now;
}

void seeWhereTheyAre(const std::vector<ThingRef>& events, int step, bool tempo)
{
    for (const ThingRef& t : events) {
        Audio& a = *t->audio;
        const auto s = std::find_if(a.states.begin(), a.states.end(), [&](const Audio::State& i) { return i.step == step; });
        if (s == a.states.end()) continue;
        const std::optional<host::AudioEvent> now = readNow(*t);
        if (!now) continue;
        arrive(*t, step, true);
        const host::AudioEvent planned = s->is;
        const bool beats = near(now->end - now->start, planned.end - planned.start), linear = now->isPart && !beats;
        const bool there = near(now->start, planned.start) && !linear, as = now->musical ? beats : now->isPart || near(now->seconds(), planned.seconds());
        if (there && as) continue;
        a.moved->elsewhere |= !there;
        a.moved->otherwise |= !as;
        a.moved->tempo |= tempo;
        if (!there)
            for (Audio::State& other : a.states) other.linear |= other.track == s->track;
        // The later ones that leave it where it is.
        for (auto i = s; i != a.states.end() && near(i->is.start, planned.start) && i->track == s->track; ++i) {
            host::AudioEvent& e = i->is;
            const bool same = i == s || near(e.end - e.start, planned.end - planned.start);
            e.endSeconds = same ? now->endSeconds : now->startSeconds + e.seconds();
            e.end = same ? now->end : host::placeAt(e.endSeconds).value_or(now->end);
            e.start = now->start, e.startSeconds = now->startSeconds;
        }
    }
}

host::Outcome crossfadesBack(const std::vector<ThingRef>& events, int step)
{
    host::Outcome o{ true };
    forLostCrossfades(events, step, [&](const host::AudioEvent& a, const host::AudioEvent& b) {
        if (!o.ok || !canCross(a, b) || (a.crossedAfter && a.crossedAfter != b.id) || (b.crossedBefore && b.crossedBefore != a.id)) return;
        if (a.crossedAfter) o = host::crossfade(a.id, b.id, false);
        if (o.ok) o = host::crossfade(a.id, b.id, true);
    });
    return o;
}

Words crossfadesMissing(const std::vector<ThingRef>& events, int step)
{
    bool any = false;
    forLostCrossfades(events, step, [&](const host::AudioEvent& a, const host::AudioEvent& b) { any |= a.crossedAfter != b.id; });
    return any ? say("the crossfade") : Words();
}

std::optional<host::AudioEvent> elsewhere(const Audio::State& s, TaskDraft& draft)
{
    if (!s.linearAt) return std::nullopt;
    host::AudioEvent e = s.is;
    const std::optional<double> start = placeAt(s.linearAt->start, draft);
    if (!start) return std::nullopt;
    e.start = *start, e.startSeconds = s.linearAt->start;
    e.endSeconds = e.isPart ? s.linearAt->end : e.startSeconds + s.is.seconds();
    e.end = placeAt(e.endSeconds, draft).value_or(s.is.end);
    if (e.musical) e.end = e.start + s.is.end - s.is.start, e.endSeconds = secondsAt(e.end, draft).value_or(e.endSeconds);
    return near(e.start, s.is.start) && near(e.end, s.is.end) ? std::nullopt : std::optional(e);
}

Words partOfOtherLength()
{
    return shorter("the audio part is not as long there as was planned, as on a track with linear time base. Bring it there in a task of its own first, and then go on from it",
                   say("the audio is not where it was meant to be"));
}

Words whyNotAsPlanned(const Thing& event, bool rests)
{
    const Audio::Moved& m = *event.audio->moved;
    if (!m.otherwise && !(m.elsewhere && rests)) return {};
    return m.tempo ? movedWithTempo(true) : partOfOtherLength();
}

} // namespace cunductor::requests
