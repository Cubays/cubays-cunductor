// What a tempo step makes of the audio events the task works on. On a track with musical time base they keep their place in the bars,
// and all but audio parts and those in Musical Mode their length in seconds; on one with linear time base they keep their second. Nobody can see
// which of the two a track has before the tempo is written: the first one is taken, and where it was the other one the steps that
// count on the place are refused then.
#pragma once
#include "event_thing.h"

namespace cunductor::requests {

// The events known by now, as the tempo step at hand leaves them.
void moveWithTempo(TaskDraft& draft);
// The same for those that became known since, for the step behind it.
void catchUpWithTempo(TaskDraft& draft);
// Within the edit: step number `step` is written, and this is where they are. tempo: it was a tempo step, else it has brought them there.
void seeWhereTheyAre(const std::vector<ThingRef>& events, int step, bool tempo);
// The tempo from before that step is back: the crossfades too that went, or became shorter, while the overlaps were others.
host::Outcome crossfadesBack(const std::vector<ThingRef>& events, int step);
Words crossfadesMissing(const std::vector<ThingRef>& events, int step);

// Of the state the step at hand begins with: where it would be with linear time base. None = in the same place.
std::optional<host::AudioEvent> elsewhere(const Audio::State& s, TaskDraft& draft);
// Why a step cannot go on from an audio part that has kept its seconds.
Words partOfOtherLength();
// Why a step cannot write now, "" = it can. rests: it counts on where the event is, not only on how long it is.
Words whyNotAsPlanned(const Thing& event, bool rests);

} // namespace cunductor::requests
