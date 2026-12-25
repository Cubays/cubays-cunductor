// What the client reads: one line for each thing he has changed. Moves of one value that go on from each other are one line, and
// none when he has moved it back.
#pragma once
#include <vector>

#include "changes_rows.h"
#include "changes_values.h"
#include "cunductor/json.h"

namespace cunductor::requests {

struct Changes {
    std::vector<HistoryRows::Row> mixer, edit;      // the oldest first
    std::vector<ValueChange> values;
};
std::vector<Json> changeLines(const Changes& c, int now);       // the oldest first; now: the second of the day

std::string timeText(int second);                   // "14:20:11"

} // namespace cunductor::requests
