// A step that gives an audio event another place, sound or name. Put back is the state before it, only in what the step changed.
#pragma once
#include "event_thing.h"
#include "list.h"

namespace cunductor::requests {

// The state the step leaves the event in is made already (nextState). shown: what is not filled in is, from that state. rests: see
// whyNotAsPlanned.
MadeStep eventStep(const ThingRef& event, unsigned fields, edit::Description shown, TaskDraft& draft, bool rests = false);

// A volume of the client: "-3 dB", "-3" or -3; "-oo" is host::kSilence.
std::optional<double> decibels(const Json& given);

// Within an edit: the crossfades of `is` that the event does not have now, where the two still lie as they have to.
host::Outcome crossfadeAgain(Thing& event, const Audio::State& is);
bool canCross(const host::AudioEvent& first, const host::AudioEvent& second);
// For the client: once the event is back from before step number `step`, {"event": its id now}.
Json backAs(Thing& event, int step);
// "the crossfade", when it has not all of `is`.
Words crossfadeMissing(Thing& event, const Audio::State& is);

} // namespace cunductor::requests
