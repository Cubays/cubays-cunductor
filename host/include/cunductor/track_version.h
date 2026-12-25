// Cubase's Track Versions: a track keeps several arrangements of its parts and plays one. Parts of another one than the active one
// are not in the project for host::readPart. UI thread. The changes only within an edit, see song.h.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "cunductor/song.h"

namespace cunductor::host {

struct TrackVersion {
    std::string name;
    int id = 0;                     // stays the same; 0 = the track has only this one, or Cubase has given none
    bool active = false;
};
std::vector<TrackVersion> versionsOf(uint64_t track);               // empty = this track cannot have any, or they cannot be read

// Behind the others and active from now on; with all parts of the active one, or empty.
Outcome newVersion(uint64_t track, bool copy, int& index);
Outcome switchVersion(uint64_t track, int index);
Outcome renameVersion(uint64_t track, int index, const std::string& name);         // only where there are two or more
bool canNameVersions();                                             // false = the core is too old
Outcome deleteVersion(uint64_t track, int index);                   // not the active one

} // namespace cunductor::host
