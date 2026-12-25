// A step that makes other parts or audio events out of some: a split, a glue. Only Undo in Cubase brings those from before back, with
// the ids they had.
#pragma once
#include <memory>
#include <vector>

#include "thing.h"

namespace cunductor::requests {

struct Remake {
    std::shared_ptr<SongEdit> edit;
    std::vector<uint64_t> was;                  // what went, by its ids
    uint64_t visit = 0;                         // they are good for; 0 = not written yet
    bool there = true;                          // as last seen

    void begin(const std::vector<ThingRef>& from);      // right before the write
    // Whether it is in place. By the row: what it made can come from an earlier step of the task, or be deleted since.
    bool look() { return there = edit->isDone().value_or(there); }
    std::vector<uint64_t> back() const;         // of `was`: those that are in the project again
};

} // namespace cunductor::requests
