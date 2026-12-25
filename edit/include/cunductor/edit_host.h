// What the task logic needs from outside: the mod implements it over Cubase, the tests with a fake.
#pragma once

#include "cunductor/step.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace cunductor::edit {

struct HistoryRow {
    uint64_t    id = 0;  // 0 = it is not ours
    std::string title;
};

class Host {
public:
    // The active project: an id that no other project ever gets, 0 = none. A project can be away and come back with its id: what its
    // steps know their things by may be void then, and they look them up again.
    virtual uint64_t activeProject() = 0;

    // The Edit History of the active project: the rows Undo would take back, the newest first, and back to before one of ours in one
    // go: Done, Nothing or NotNow. his: also through rows of his; Working is then that it stopped on the way and can go on later.
    virtual std::vector<HistoryRow> historyRows() = 0;
    virtual Progress undoTo(uint64_t row, bool his) = 0;

    virtual int64_t steadyMs() = 0;  // never jumps; expiry, waits and time limits are measured with it
    virtual int64_t wallMs() = 0;    // Unix time, for receipts
    // Fills `out` from a cryptographic generator; false = no random bytes to be had.
    virtual bool randomBytes(uint8_t* out, size_t size) = 0;

protected:
    ~Host() = default;
};

}  // namespace cunductor::edit
