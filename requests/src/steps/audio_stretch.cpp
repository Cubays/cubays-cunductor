// {"kind":"audio.stretch","event":"a-..","factor":0.5}, or "bars":4, or "end":[13,1], or "bpm":128 with "file_bpm":120
#include <cmath>

#include "cunductor/texts.h"
#include "event_plan.h"
#include "event_step.h"
#include "event_tempo.h"
#include "names.h"
#include "song_clock.h"

namespace cunductor::requests {

MadeStep audioStretch(const Json& args, TaskDraft& draft)
{
    if (const std::string why = host::audioMissing(); !why.empty() || !draft.song()) return noStep("unavailable", "Audio events cannot be stretched here: " + why + '.');
    const Meant event = eventMeant(args["event"].str(), draft);
    if (!event.thing) return noStep(event.reason, event.why);
    const ThingRef& e = event.thing;
    if (const std::string why = whyNot(*e); !why.empty()) return noStep("locked", why);
    const int given = !args["factor"].isNull() + !args["bars"].isNull() + !args["end"].isNull() + !args["bpm"].isNull();
    if (given != 1) return noStep("bad_step", "It needs one of \"factor\", \"bars\", \"end\" and \"bpm\".");

    Audio::State next = e->audio->last();
    const host::AudioEvent was = next.is;
    if (was.isPart) return noStep("wrong_kind", "This is an audio part, and only audio events can be stretched. The user can turn it into audio events with Audio > Dissolve Part.");
    if (was.musical) return noStep("musical_mode", "Its file is in Musical Mode: Cubase stretches it to the tempo of the project by itself. For another length of its own Musical Mode has to be off first. It is switched off with {\"kind\":\"audio_clip.set\",\"event\":...,\"musical_mode\":false}, for every audio event of that file; the user finds the switch as Follow Tempo in the Info Line and the Sample Editor.");
    const std::optional<host::AudioEvent> far = elsewhere(next, draft);
    bool rests = false;
    double to = 0;
    if (!args["factor"].isNull()) {
        const double factor = args["factor"].numberOr(0);
        if (!(factor > 0) || !std::isfinite(factor)) return noStep("bad_step", "\"factor\" says how many times as long it becomes: 2 is twice as long and half as fast.");
        to = was.stretch * factor;
    } else if (!args["bpm"].isNull()) {
        const double bpm = args["bpm"].numberOr(0), file = args["file_bpm"].isNull() ? e->audio->clip.bpm : args["file_bpm"].numberOr(0);
        if (!(bpm > 0) || !std::isfinite(bpm)) return noStep("bad_step", "\"bpm\" is the tempo it is to have, for example 128.");
        if (!(file > 0) || !std::isfinite(file))
            return noStep("no_tempo", "Cubase does not know the tempo of this file. Give it as \"file_bpm\", or say with \"bars\" how long the event is to be.");
        to = file / bpm;
    } else {
        double end = 0;
        std::optional<double> stop;             // the second it is to end at
        if (!args["end"].isNull()) {
            const std::vector<Json>& at = args["end"].items();
            if (at.size() != 2) return noStep("bad_step", "\"end\" is [bar, beat].");
            if (const std::string why = readPlace(at[0], at[1], draft.bars, end); !why.empty()) return noStep("out_of_range", why + '.');
            stop = secondsAt(end, draft);
            rests = far.has_value();
        } else {
            const int64_t bars = args["bars"].intOr(0);
            const auto endOf = [&](const host::AudioEvent& e) -> std::optional<double> {
                const std::optional<host::Bar> in = draft.bars.around(e.start);
                const std::optional<host::Bar> after = in && bars >= 1 && bars < 100000 ? draft.bars.number(in->number + (int)bars) : std::nullopt;
                return after ? secondsAt(after->start + e.start - in->start, draft) : std::nullopt;
            };
            stop = endOf(was);
            if (!stop) return noStep("bad_step", "\"bars\" is the length in whole bars, at least 1.");
            const std::optional<double> there = far ? endOf(*far) : std::nullopt;
            rests = far && !(there && std::fabs(*there - far->startSeconds - (*stop - was.startSeconds)) < 1e-4);
        }
        if (!stop || *stop <= was.startSeconds) return noStep("out_of_range", "Its end has to be after its start, which is " + placeText(was.start, draft.bars) + '.');
        to = was.stretch * (*stop - was.startSeconds) / was.seconds();
    }
    if (std::fabs(to / was.stretch - 1) < 1e-6) return noStep("no_change", "The audio is that long already.");
    if (const std::string why = stretchTo(next, to, draft); !why.empty()) return noStep("out_of_range", why);
    for (const ThingRef& other : { next.before.lock(), next.after.lock() }) rests |= other && (far || elsewhere(other->audio->last(), draft));
    nextState(e, draft).is = next.is;
    followCrossfades(e, draft);
    edit::Description d;
    d.title = say("Stretch audio {0} on {1}", e->label, next.track->label);
    return eventStep(e, kStretch, std::move(d), draft, rests);
}

} // namespace cunductor::requests
