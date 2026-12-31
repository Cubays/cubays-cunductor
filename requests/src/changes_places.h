// Where the things that Cubase's histories name lie in the song now, and how loud an audio event is: a history has only their names.
// For one answer. UI thread.
#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "cunductor/song.h"

namespace cunductor::requests {

class ChangePlaces {
public:
    struct Thing {                      // a MIDI part, an audio event or an audio part
        double start = 0, end = 0;
        std::string name;
        double volume = 0;              // dB
    };
    std::vector<Thing> called(uint64_t track, const std::string& name);         // all of that name
    std::optional<std::pair<int, int>> bars(const std::vector<Thing>& of);      // from .. to; none = there are none

private:
    std::map<uint64_t, std::vector<Thing>> on_;     // each track
    host::Bars bars_;
};

} // namespace cunductor::requests
