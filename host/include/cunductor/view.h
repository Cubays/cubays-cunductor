// Selecting and bringing into sight. Nothing of it changes the project or is in a history, and the keyboard stays where it
// is. UI thread.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace cunductor::host {

struct Marked;

// NotSeen: done, but he cannot see it. Keeps: the part is selected, but the editor keeps what it shows.
enum class Sight { Done, NotSeen, Keeps, Busy, Typing, Gone, Failed };

std::string viewMissing();          // "" = this Cubays core can, else why not
// ... and scrolls to it. The record enable follows as at a click where Cubase is set so; an older core leaves it as it is.
Sight selectTrack(uint64_t track);
// The tracks of all this, and those it lies on: selects them and scrolls to the first from the top he can see. Arms nothing.
Sight selectTracksOf(const Marked& all);
Sight selectPart(uint64_t part);            // scrolls to its track; arms nothing
Sight selectNotes(uint64_t part, const std::vector<uint64_t>& notes);      // an editor that shows the part follows
Sight openEditor(uint64_t part);            // in the Lower Zone; selects the part
Sight showSpan(double from, double to);     // zooms the project window to it, in quarter notes
// Brings `from` to the left edge and leaves the zoom. An older core cannot: it zooms to from..to.
Sight scrollAlong(double from, double to);
std::optional<std::pair<double, double>> visibleSpan();     // what it shows; none = that cannot be told

} // namespace cunductor::host
