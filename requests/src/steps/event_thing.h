// An audio event, or an audio part, that a step works on: as it was found, and as each step of the task leaves it.
#pragma once
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "cunductor/audio_event.h"
#include "cunductor/tempo.h"
#include "thing.h"

namespace cunductor::requests {

enum EventField : unsigned {
    kPlace = 1, kTrack = 2, kLength = 4,            // kLength: which piece of the sound it plays
    kVolume = 8, kFadeIn = 16, kFadeOut = 32, kPitch = 64, kStretch = 128, kMute = 256, kName = 512,
    kCrossfade = 1024,                              // with the one after it
    kAll = 2047,
};

struct Audio {
    struct State {
        int step = -1;                              // that leaves it so, -1 = it was found so
        host::AudioEvent is;
        ThingRef track;
        std::weak_ptr<Thing> before, after;         // crossfaded with
        std::set<uint64_t> ids;                     // it had while it was so; empty = not known
        struct Linear {
            double start = 0, end = 0;
        };
        std::optional<Linear> linearAt;             // behind a tempo step, or of a part a step has moved: the seconds it has if its track has linear time base
        bool linear = false;                        // it has
        int import = -1;                            // the step of the task that brings its file in, see event_import.h
        bool lengthOpen = false;                    // ... and only then its length is known
    };
    std::vector<State> states;                      // in the order of the steps
    size_t at = 0;                                  // the one it was last brought into
    host::AudioClip clip;
    std::vector<size_t> steps;                      // of the task that work on it
    std::optional<size_t> root;                     // the last one that made another event of it
    bool deleted = false;                           // a step of the task does that ...
    bool takenOut = false;                          // ... and has done it once: when it is gone, it is gone by that
    std::function<bool()> madeStill;                // of one the task makes: what made it is in place
    std::optional<State> left;                      // as it was when the task was done
    std::string leftInside;                         // ... and what was in it

    struct Moved {                                  // what came out once a tempo step was written, or a part moved, see event_tempo.h
        bool tempo = false;                         // by a tempo step
        bool elsewhere = false, otherwise = false;  // in another place than was planned; in another length, or without its crossfade
    };
    std::shared_ptr<Moved> moved = std::make_shared<Moved>();       // the halves of an event have the same one

    const State& last() const { return states.back(); }
};

Meant eventMeant(const std::string& ref, TaskDraft& draft);
// One that is in the project; none = it is not. For the partner of a crossfade too.
ThingRef eventThing(uint64_t event, TaskDraft& draft);
// One this step makes, as `is`.
ThingRef newEvent(Audio::State is, TaskDraft& draft);

// The state the step that is being made leaves it in: a copy of the last one, to be changed.
Audio::State& nextState(const ThingRef& event, TaskDraft& draft);
// Which earlier steps a change of it needs, and those one needs that makes others of it.
std::vector<size_t> needsFor(const Thing& event);
std::vector<size_t> needsToRemake(const Thing& event);
void need(std::vector<size_t>& all, size_t step);

// ---- in the project
std::optional<host::AudioEvent> readNow(Thing& event);      // none = it is not there, or nobody can tell
bool deletedByUs(const Thing& event);                       // it is not there because a step of the task has deleted it
// After step number `step` was written, or put back.
void arrive(Thing& event, int step, bool there);
void arriveAll(const std::vector<ThingRef>& events, int step, bool there);     // those of them the step has changed
const Audio::State& stateOf(const Thing& event, int step, bool there);
// It has in every one of the fields what a state before the step had, or one after it.
bool isAsIn(const Thing& event, const host::AudioEvent& now, unsigned fields, int step, bool after);
Words otherEvent(Thing& event);                             // see otherPart
void remember(Thing& event);                                // it is as the task leaves it
void changedSince(Thing& event, Since& since);
std::string insideOf(uint64_t part);                        // all that can be read of its events

// ---- in words
Words textOf(const host::AudioEvent& e, const Thing& track, unsigned fields, host::Bars& bars);
std::string placeText(double place, host::Bars& bars);      // "[9, 2.5]", as the client writes it

} // namespace cunductor::requests
