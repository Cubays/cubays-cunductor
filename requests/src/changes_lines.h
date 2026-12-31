// The rows of Cubase's two histories as the things he has done, one for each value, part, track or plug-in. Moves of one value that go
// on from each other are one, and none when he has moved it back.
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "changes_rows.h"
#include "cunductor/json.h"

namespace cunductor::requests {

struct ChangeLine {
    int second = 0;                     // of the day
    size_t row = 0;                     // of one row have the same number
    std::string what;                   // "part deleted", "Volume"
    std::string title;                  // the row's own one, "" = `what` says it
    std::string name, part, track;      // "" = none, or there is none to tell; of a track itself only `track`
    uint64_t trackId = 0;
    int count = 0;                      // of things without a name: notes, points
    Json values = Json::object();       // what only this one has: "plugin", "old", "new" ...
    bool moved = false;                 // a value that went from "old" to "new"
    std::string knobOf;                 // ... of this plug-in
    enum class Kind { Other, Level, Deleted, Muted, Unmuted, EventVolume } kind = Kind::Other;
    bool louder = false;                // of a Level
    bool undone = false, during = false;        // during: it came while we wrote
};

std::vector<ChangeLine> changeLines(const std::vector<HistoryRows::Row>& mixer, const std::vector<HistoryRows::Row>& edit, int now);      // the oldest first; now: the second of the day

std::string timeText(int second);                   // "14:20:11"

} // namespace cunductor::requests
