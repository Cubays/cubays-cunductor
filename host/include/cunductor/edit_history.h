// The Edit History of the active project: its rows, and back to before one of ours. UI thread.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "cunductor/song.h"

namespace cunductor::host {

struct HistoryRow {
    uint64_t id = 0;                // of ours, 0 = not ours
    std::string title;
    bool done = true;               // false = undone: Redo does it again
    int secondOfDay = 0;            // by the computer's clock
};
std::vector<HistoryRow> historyRows(size_t most = 100000);      // the newest first, the undone ones before those Undo takes

// Everything from the top down to this row of ours, in one go. Only while all of them are ours, else nothing; with `his` also through
// his rows. `later` and `left`: some of it is undone, and the rest can be when he has ended what `why` names.
Outcome undoTo(uint64_t row, bool his = false);
// Why undoTo() would only be tried again later, "" = it goes. More than notNow(): he can be typing the name of a track.
Words undoNotNow();

// These rows of ours came of one change, the newest first: from now on all of them go by the number of the oldest, so that undoTo()
// takes them together. That number; 0 = there are none.
uint64_t asOne(const std::vector<uint64_t>& rows);

uint64_t newestRow();               // 0 = Undo takes one that is not ours, or none

} // namespace cunductor::host
