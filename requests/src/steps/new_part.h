// A step that puts parts on a track: an empty one, or copies of one. Put back deletes them while they are as this task left them.
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "cunductor/step.h"
#include "thing.h"

namespace cunductor::requests {

// Links made earlier in this task are not in Cubase yet when a rename is planned.
struct PlannedLinks {
    std::vector<std::pair<ThingRef, ThingRef>> copies;
};

struct NewParts {
    std::vector<ThingRef> parts;                        // all on the same track
    std::function<host::Outcome(Thing& part)> make;     // sets its handle
    edit::Description shown;
    std::vector<host::Bar> bars;                        // the first and the last
    ThingRef source;                                    // of copies
    bool shared = false;                                // ... and what is in them is in the source too
};
std::unique_ptr<edit::Step> newParts(NewParts what, std::shared_ptr<SongEdit> edit);

// A part this step makes, planned on its track.
ThingRef plannedPart(const ThingRef& track, std::string name, double start, double end, TaskDraft& draft);
// The warning where [start, end) lies on top of another part of the track, as this task leaves it; "" = it does not. Cubase plays both.
Words onTopOf(Thing& track, double start, double end, const Thing* self, TaskDraft& draft);

} // namespace cunductor::requests
