// Where tracks lie in the track list once the steps made so far are done: what "above" that one and "in" that folder mean to the
// step that comes next.
#pragma once
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/json.h"
#include "thing.h"

namespace cunductor::requests {

struct RowOrder {
    struct In {
        uint64_t folder = 0;        // 0 = in none, or in `made`
        ThingRef made;              // a folder of this task
        bool own = false;           // the folder Cubase keeps for new tracks of that kind: which one it is shows only when the track is there

        bool operator==(const In&) const = default;
    };
    struct Row {
        uint64_t handle = 0;
        ThingRef thing;             // of a track of this task, one it moves, and one something goes next to: these are found again later
        In in;
        bool upper = false;         // the part of a divided track list, on the top level
    };
    bool read = false;                      // a step has asked
    std::vector<Row> before, after;         // only the order among tracks of one folder counts
};

struct TrackPlace {
    RowOrder::In in;
    ThingRef folder;                // `in`; NULL = in none, or not known yet
    ThingRef above;                 // right above that one, which lies there too; NULL = at the end
};
TrackPlace placeOf(const ThingRef& track, TaskDraft& draft);

struct PlaceMeant {
    std::optional<TrackPlace> place;
    const char* reason = "";        // without a place
    std::string why;
};
// From "above", "below" and "folder" of the client, one of them at most. `moving`: the track that goes there, NULL = a new one.
PlaceMeant placeMeant(const Json& args, const ThingRef& moving, const TrackPlace& otherwise, TaskDraft& draft);

void putInOrder(const ThingRef& track, const TrackPlace& to, TaskDraft& draft);
void takeOutOfOrder(uint64_t track, TaskDraft& draft);              // it is deleted
std::vector<std::string> namesInside(const ThingRef& folder, TaskDraft& draft);      // of the tracks that will be right in it

// "above Vox", "above Vox in Drums", "at the end of Drums", "at the end of the track list".
Words wordsFor(const TrackPlace& place);

} // namespace cunductor::requests
