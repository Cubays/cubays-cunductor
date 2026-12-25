// Which version of its track something was in that was deleted: it can only come back into the one that is active.
#pragma once
#include <algorithm>
#include <vector>

#include "cunductor/track_version.h"

namespace cunductor::requests {

inline int activeVersion(uint64_t track)
{
    for (const host::TrackVersion& v : host::versionsOf(track))
        if (v.active) return v.id;
    return 0;
}
// 0 = it was the only one then: the first one now.
inline bool showsVersion(uint64_t track, int version)
{
    const std::vector<host::TrackVersion> all = host::versionsOf(track);
    return version ? activeVersion(track) == version : all.empty() || all.front().active;
}

} // namespace cunductor::requests
