// What he points at, as the tools tell it. Places are [bar, beat], and a "to" is where it ends, not in it any more.
#pragma once
#include <vector>

#include "cunductor/json.h"
#include "cunductor/markers.h"
#include "cunductor/pointing.h"
#include "cunductor/song.h"

namespace cunductor::requests {

// For the context: only what is there. "here" is the one that is meant by "here" or "these bars", "by" which one it was:
// a range, the one in the Key Editor, the selected notes, the selected parts and audio, the locators while the cycle is on. "disagrees"
// names those after it that mean other bars, neither inside of it nor around it.
Json pointingResult(const host::Pointing& p, const std::vector<host::Marker>& markers, host::Bars& bars);

// The markers as sections of the song, for the list of the project. A position marker's goes on to the next one of them.
Json sectionsResult(const std::vector<host::Marker>& markers, host::Bars& bars);

} // namespace cunductor::requests
