// {"kind":"audio.move","event":"a-..","bar":11,"beat":1,"track":"t-.."}: another place, another audio track, or both
#include <cmath>

#include "cunductor/texts.h"
#include "event_plan.h"
#include "event_step.h"
#include "event_tempo.h"
#include "names.h"

namespace cunductor::requests {

MadeStep audioMove(const Json& args, TaskDraft& draft)
{
    if (const std::string why = host::audioMissing(); !why.empty() || !draft.song()) return noStep("unavailable", "Audio events cannot be moved here: " + why + '.');
    const Meant event = eventMeant(args["event"].str(), draft);
    if (!event.thing) return noStep(event.reason, event.why);
    const ThingRef& e = event.thing;
    if (const std::string why = whyNot(*e); !why.empty()) return noStep("locked", why);
    const bool placed = !args["bar"].isNull() || !args["beat"].isNull();
    if (!placed && args["track"].isNull()) return noStep("bad_step", "It needs \"bar\", where the event goes, or \"track\", the audio track it goes to.");
    const ThingRef from = e->audio->last().track;
    const Meant to = args["track"].isNull() ? Meant{ from, "", {} } : trackMeant(args["track"].str(), draft);
    if (!to.thing) return noStep(to.reason, to.why);
    if (to.thing->type != "audio") return noStep("wrong_kind", "Audio events go on audio tracks. " + typeOf(*to.thing) + '.');

    double start = e->audio->last().is.start;
    const double was = start;
    if (placed)
        if (const std::string why = readPlace(args["bar"], args["beat"].isNull() ? Json(1) : args["beat"], draft.bars, start); !why.empty()) return noStep("out_of_range", why + '.');
    const bool moves = std::fabs(start - was) >= host::kSamePlace, changes = to.thing != from;
    if (!moves && !changes) return noStep("no_change", "The audio is there already.");

    Audio::State next = e->audio->last();
    if (const std::string why = moves ? moveTo(next, start, draft) : std::string(); !why.empty()) return noStep("out_of_range", why);
    bool rests = false;
    for (const ThingRef& other : { next.before.lock(), next.after.lock() }) rests |= other && (elsewhere(e->audio->last(), draft) || elsewhere(other->audio->last(), draft));
    edit::Description d;
    if (changes) {
        d.title = say("Move audio {0} from {1} to {2}", e->label, from->label, to.thing->label);
        if (const ThingRef before = e->audio->last().before.lock()) crossfadeOff(before, draft);
        crossfadeOff(e, draft);
        if (to.thing->made) d.needs = { to.thing->step };
    } else {
        d.title = say("Move audio {0} on {1}", e->label, from->label);
    }
    Audio::State& s = nextState(e, draft);
    s.is = next.is, s.linearAt = next.linearAt;
    s.track = to.thing;
    followCrossfades(e, draft);
    MadeStep made = eventStep(e, (moves ? kPlace : 0u) | (changes ? kTrack : 0u), std::move(d), draft, rests);
    if (changes) to.thing->events.push_back(e);
    return made;
}

} // namespace cunductor::requests
