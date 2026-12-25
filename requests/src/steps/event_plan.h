// What Cubase will make of an audio event, worked out before anything is written. Each takes the state the step at hand leaves the
// event in (nextState), and answers "" = it goes, or why not, for the client.
#pragma once
#include <string>

#include "event_thing.h"

namespace cunductor::requests {

constexpr double kShortest = 0.001;         // seconds, of an event and of an overlap

// Why nothing of the step can be done to it: it is locked.
std::string whyNot(const Thing& event);
std::string pastTheEnd(TaskDraft& draft);   // what is asked would end after the project

std::string moveTo(Audio::State& s, double start, TaskDraft& draft);
std::string trimTo(const Audio& audio, Audio::State& s, double start, double end, TaskDraft& draft);
std::string stretchTo(Audio::State& s, double stretch, TaskDraft& draft);
std::string fadesFit(const Audio::State& s);
// Both halves of `s`, cut at `place`. `s` becomes the first one.
std::string cutAt(Audio::State& s, Audio::State& second, double place, TaskDraft& draft);

// The first of the two, from the left, and why they cannot be crossfaded.
std::string overlap(const Audio::State& first, const Audio::State& second, TaskDraft& draft);
void crossfadeOn(const ThingRef& first, const ThingRef& second, TaskDraft& draft);
void crossfadeOff(const ThingRef& first, TaskDraft& draft);     // with the one after it; the fades stay
// The event was moved, trimmed or stretched by this step: its crossfades are as long as the overlaps are now, or end.
void followCrossfades(const ThingRef& event, TaskDraft& draft);

} // namespace cunductor::requests
