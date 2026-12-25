#include "event_plan.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "event_import.h"
#include "list.h"
#include "song_clock.h"

namespace cunductor::requests {
namespace {

constexpr double kSame = 5e-5;              // seconds, as the core takes two places for one

std::string seconds(double v)
{
    char text[32];
    snprintf(text, sizeof text, "%.2f s", v);
    return text;
}

// From `start` on, so many seconds long.
std::string span(host::AudioEvent& e, double start, double length, TaskDraft& draft)
{
    const std::optional<double> from = secondsAt(start, draft), end = from ? placeAt(*from + length, draft) : std::nullopt;
    if (!end || start < 0) return "That is not a place in this project.";
    if (*end > draft.song()->length + 1e-3) return pastTheEnd(draft);
    e.start = start, e.end = *end;
    e.startSeconds = *from, e.endSeconds = *from + length;
    return {};
}

void fitFades(host::AudioEvent& e)
{
    e.fadeIn = std::min(e.fadeIn, e.seconds());
    e.fadeOut = std::min(e.fadeOut, e.seconds() - e.fadeIn);
}

} // namespace

std::string whyNot(const Thing& event)
{
    return event.audio->last().is.locked ? "This audio event is locked in Cubase. The user can unlock it with Edit > Unlock." : std::string();
}

std::string pastTheEnd(TaskDraft& draft)
{
    return "The audio would end after bar " + std::to_string(draft.song()->lastBar) + ", the last one of the project. The user can make the project longer in Project Setup.";
}

std::string moveTo(Audio::State& s, double start, TaskDraft& draft)
{
    const double length = s.is.end - s.is.start, seconds = s.linearAt ? s.linearAt->end - s.linearAt->start : s.is.seconds();
    s.linearAt.reset();
    if (const std::string why = span(s.is, start, s.is.seconds(), draft); !why.empty() || !s.is.keepsBeats()) return why;
    s.is.end = start + length;
    if (s.is.end > draft.song()->length + 1e-3) return pastTheEnd(draft);
    s.is.endSeconds = secondsAt(s.is.end, draft).value_or(s.is.endSeconds);
    if (s.is.isPart) s.linearAt = { s.is.startSeconds, s.is.startSeconds + seconds };
    return {};
}

std::string trimTo(const Audio& audio, Audio::State& s, double start, double end, TaskDraft& draft)
{
    if (const std::string why = lengthOpen(s); !why.empty()) return why;
    host::AudioEvent& e = s.is;
    const std::optional<double> from = secondsAt(start, draft), to = secondsAt(end, draft);
    if (!from || !to || end > draft.song()->length + host::kSamePlace) return pastTheEnd(draft);
    if (*to - *from < kShortest) return "Its end has to be after its start.";
    if (!e.isPart) {
        const double first = std::max(0.0, e.startSeconds - std::max(0.0, e.offset)), last = std::max(e.endSeconds, e.startSeconds - e.offset + audio.clip.seconds * e.stretch);
        if (*from < first - kSame || *to > last + kSame)
            return "Its sound goes from " + placeText(placeAt(first, draft).value_or(e.start), draft.bars) + " to " + placeText(placeAt(last, draft).value_or(e.end), draft.bars) +
                   ": it can start and end between these. To make it longer, stretch it with audio.stretch, or repeat it with audio.copy.";
    }
    if (!e.isPart) e.offset += *from - e.startSeconds;
    e.start = start, e.end = end;
    e.startSeconds = *from, e.endSeconds = *to;
    s.linearAt.reset();
    fitFades(e);
    return {};
}

std::string stretchTo(Audio::State& s, double stretch, TaskDraft& draft)
{
    if (const std::string why = lengthOpen(s); !why.empty()) return why;
    if (!(stretch >= 0.1 * (1 - 1e-9) && stretch <= 10 * (1 + 1e-9))) {
        char text[160];
        snprintf(text, sizeof text, "That would be %.4g times the length it has in its file. Cubase takes 0.1 to 10; now it is %.4g.", stretch, s.is.stretch);
        return text;
    }
    const double by = stretch / s.is.stretch;
    if (const std::string why = span(s.is, s.is.start, s.is.seconds() * by, draft); !why.empty()) return why;
    s.is.offset *= by;
    s.is.stretch = stretch;
    fitFades(s.is);
    return {};
}

std::string fadesFit(const Audio::State& s)
{
    if (s.is.fadeIn >= 0 && s.is.fadeOut >= 0 && s.is.fadeIn + s.is.fadeOut <= s.is.seconds() + kSame) return {};
    return "The event is " + seconds(s.is.seconds()) + " long. The two fades cannot be longer than that together; they would be " + seconds(s.is.fadeIn) + " and " + seconds(s.is.fadeOut) + '.';
}

std::string cutAt(Audio::State& s, Audio::State& second, double place, TaskDraft& draft)
{
    if (const std::string why = lengthOpen(s); !why.empty()) return why;
    const std::optional<double> at = secondsAt(place, draft);
    if (!at || *at < s.is.startSeconds + kShortest || *at > s.is.endSeconds - kShortest)
        return "It can only be cut inside: it goes from " + placeText(s.is.start, draft.bars) + " to " + placeText(s.is.end, draft.bars) + '.';
    if ((s.before.lock() && *at < s.is.startSeconds + s.is.fadeIn + kShortest) || (s.after.lock() && *at > s.is.endSeconds - s.is.fadeOut - kShortest))
        return "There is a crossfade at that place. Cut it somewhere else, or take the crossfade off first with audio.crossfade and \"on\": false.";
    s.linearAt.reset();
    second = s;
    second.before.reset();
    s.after.reset();
    s.is.end = second.is.start = place;
    s.is.endSeconds = second.is.startSeconds = *at;
    if (!s.is.isPart) second.is.offset += *at - s.is.startSeconds;
    s.is.fadeOut = second.is.fadeIn = 0;
    fitFades(s.is), fitFades(second.is);
    return {};
}

std::string overlap(const Audio::State& a, const Audio::State& b, TaskDraft& draft)
{
    for (const Audio::State* s : { &a, &b })
        if (const std::string why = lengthOpen(*s); !why.empty()) return why;
    const double over = a.is.endSeconds - b.is.startSeconds;
    if (over < kShortest)
        return "They do not overlap: the first one ends at " + placeText(a.is.end, draft.bars) + " and the second one starts at " + placeText(b.is.start, draft.bars) +
               ". Draw one over the other first with audio.change, in a step before this one, for example the \"end\" of the first one half a beat later.";
    if (a.is.endSeconds > b.is.endSeconds + kSame) return "The second one lies inside the first one. For a crossfade the second one has to end after the first one.";
    if (a.is.fadeIn + over > a.is.seconds() + kSame || over + b.is.fadeOut > b.is.seconds() + kSame)
        return "The overlap of " + seconds(over) + " and the fade at the other end are longer than the event. Make that fade shorter first with audio.change.";
    return {};
}

void crossfadeOff(const ThingRef& first, TaskDraft& draft)
{
    const ThingRef second = first->audio->last().after.lock();
    if (!second) return;
    nextState(first, draft).after.reset();
    nextState(second, draft).before.reset();
}

void crossfadeOn(const ThingRef& first, const ThingRef& second, TaskDraft& draft)
{
    if (first->audio->last().after.lock() != second) {
        crossfadeOff(first, draft);
        if (const ThingRef other = second->audio->last().before.lock()) crossfadeOff(other, draft);
    }
    Audio::State &a = nextState(first, draft), &b = nextState(second, draft);
    a.after = second, b.before = first;
    a.is.fadeOut = b.is.fadeIn = a.is.endSeconds - b.is.startSeconds;
}

void followCrossfades(const ThingRef& event, TaskDraft& draft)
{
    const auto follow = [&](const ThingRef& first) {
        const ThingRef second = first ? first->audio->last().after.lock() : nullptr;
        if (!second) return;
        const host::AudioEvent &a = first->audio->last().is, &b = second->audio->last().is;
        const bool still = first->audio->last().track == second->audio->last().track && a.endSeconds - b.startSeconds >= kShortest && a.start <= b.start && a.endSeconds <= b.endSeconds + kSame;
        if (still) crossfadeOn(first, second, draft);
        else crossfadeOff(first, draft);
    };
    follow(event);
    follow(event->audio->last().before.lock());
}

} // namespace cunductor::requests
