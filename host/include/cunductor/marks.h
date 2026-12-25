// The frames in the project window around what a task has written: tracks, and what lies on them. They are on the screen only.
// UI thread.
#pragma once
#include <cstdint>
#include <vector>

namespace cunductor::host {

struct Marked {
    std::vector<uint64_t> tracks, parts, events;        // by their handles; events: audio

    bool empty() const { return tracks.empty() && parts.empty() && events.empty(); }
    bool operator==(const Marked&) const = default;
};

// These and no others. False = this core cannot, or not in this Cubase.
bool mark(const Marked& marked);

// His switch on the Settings page, read each time.
bool marksWanted();
void onMarksWanted(void (*fn)());

} // namespace cunductor::host
