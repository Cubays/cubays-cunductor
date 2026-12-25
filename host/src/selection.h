// Which track an answer is about. Cubase-free.
#pragma once
#include <vector>

#include "cunductor/context.h"

namespace cunductor::host {

struct Row {                    // one track of the project window's list, in its order
    const void* handle;
    bool selected;
};

struct Choice {
    Selection selection;
    std::vector<int> rows;      // the selected ones, as indices into the list
    bool hidden;                // the active track is selected too but not in the list
    int count;                  // rows and the hidden one
};

// active: the first selected track with a mixer channel (CuHost::activeTrack), NULL = none. activeAlive: it still has a name.
Choice choose(const std::vector<Row>& list, const void* active, bool activeAlive);

} // namespace cunductor::host
