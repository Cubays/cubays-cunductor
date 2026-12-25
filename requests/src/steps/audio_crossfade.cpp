// {"kind":"audio.crossfade","event":"a-..","with":"a-..","on":true}: over where the two overlap
#include "cunductor/texts.h"
#include "event_plan.h"
#include "event_step.h"
#include "event_tempo.h"

namespace cunductor::requests {

MadeStep audioCrossfade(const Json& args, TaskDraft& draft)
{
    if (const std::string why = host::audioMissing(); !why.empty() || !draft.song()) return noStep("unavailable", "Audio events cannot be crossfaded here: " + why + '.');
    if (!args["on"].isNull() && !args["on"].isBool()) return noStep("bad_step", "\"on\" is true or false.");
    ThingRef two[2];
    for (int i = 0; i < 2; ++i) {
        const Meant event = eventMeant(args[i ? "with" : "event"].str(), draft);
        if (!event.thing) return noStep(event.reason, event.why);
        two[i] = event.thing;
        if (two[i]->audio->last().is.isPart) return noStep("wrong_kind", "Only audio events can be crossfaded, and one of the two is an audio part.");
        if (const std::string why = whyNot(*two[i]); !why.empty()) return noStep("locked", why);
    }
    if (two[0] == two[1]) return noStep("bad_step", "\"event\" and \"with\" are two different events.");
    if (two[0]->audio->last().is.start > two[1]->audio->last().is.start) std::swap(two[0], two[1]);
    const ThingRef &first = two[0], &second = two[1];
    const Audio::State &a = first->audio->last(), &b = second->audio->last();
    if (a.track != b.track) return noStep("wrong_track", "The two are on different tracks. Only events on the same track can be crossfaded: bring one over with audio.move first.");
    const bool on = args["on"].boolOr(true), is = a.after.lock() == second;
    if (on == is) return noStep("no_change", on ? "The two are crossfaded already." : "The two are not crossfaded.");
    if (const std::string why = on ? overlap(a, b, draft) : std::string(); !why.empty()) return noStep("no_overlap", why);
    const bool rests = on && (elsewhere(a, draft) || elsewhere(b, draft));
    if (on) {
        crossfadeOn(first, second, draft);
    } else {
        crossfadeOff(first, draft);
        nextState(first, draft).is.fadeOut = 0;
        nextState(second, draft).is.fadeIn = 0;
    }
    edit::Description d;
    const ThingRef track = first->audio->last().track;
    d.title = on ? say("Crossfade {0} and {1} on {2}", first->label, second->label, track->label) : say("Remove the crossfade of {0} and {1} on {2}", first->label, second->label, track->label);
    return eventStep(first, kCrossfade, std::move(d), draft, rests);
}

} // namespace cunductor::requests
