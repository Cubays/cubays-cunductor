// The audio event an audio.import makes, for the steps after it. Its name, and where Cubase stretches it also its length, are known
// only once it is there.
#pragma once
#include <string>
#include <vector>

#include "event_thing.h"

namespace cunductor::requests {

// `file` is on `track` from `start` on, `seconds` long as it is; open: Cubase may stretch it to the tempo.
ThingRef importedEvent(const ThingRef& track, const std::string& file, double start, double seconds, bool open, TaskDraft& draft);
// Why a step that counts on its length cannot be planned, for the client. "" = it can.
std::string lengthOpen(const Audio::State& s);
// The import is written: what every state that comes from it was waiting for.
void settle(const std::vector<ThingRef>& events, Thing& imported, const host::AudioEvent& now);

} // namespace cunductor::requests
