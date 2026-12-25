// Mute and solo of a track that is deleted: Cubase's Undo brings the track back without them.
#pragma once
#include <cstdint>
#include <vector>

#include "cunductor/mixer.h"

namespace cunductor::requests {

class TrackSwitches {
public:
    void note(uint64_t track);                          // right before it is deleted
    bool setAgain(uint64_t track) const;                // the track is there again; true = something was written
    Words missing(uint64_t track, const Words& name) const;     // "the mute of Vox", "" = they are as they were

private:
    std::vector<host::MixValue> on_;                    // the mute first: while something is soloed none can be set
};

} // namespace cunductor::requests
