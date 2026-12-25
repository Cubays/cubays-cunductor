// What he has set on a track of ours, of the kinds that are in no row of the Edit History: it goes when Undo takes the track.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/project.h"

namespace cunductor::requests {

// `left`, `inserts`: the mixer and the number of inserts as the track was made. "Vital on Bass", "the volume of Bass" ...; only what
// is certain.
std::vector<Words> hisOnTrack(uint64_t track, const std::string& name, const std::optional<host::TrackMix>& left, size_t inserts);

// Whose output or send goes to the track now: "the output of Vox", "send 2 of Keys".
std::vector<Words> playsInto(uint64_t track);

} // namespace cunductor::requests
