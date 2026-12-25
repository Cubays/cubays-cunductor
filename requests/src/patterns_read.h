// The pattern events of a track, for the reading requests.
#pragma once
#include <cstdint>
#include <map>
#include <vector>

#include "cunductor/json.h"
#include "cunductor/pattern.h"
#include "cunductor/song.h"

namespace cunductor::requests {

// Onto a track's row of the project: "pattern_events", how many, and "pattern_bars", [first bar, last bar] of each stretch of them.
void patternsOnto(Json& row, uint64_t track);

// One pattern as "notes" answers it, without its events. What is as usual is not in it: a lane says what is different from the
// pattern and what most of its steps have, a step what is different from its lane. Null = the track does not have it.
Json patternRead(const host::Pattern& pattern);

// For "notes": the patterns that are played from one place of the project to another, each once with its events, in the order
// they are first played.
class PatternsRead {
public:
    PatternsRead() = default;
    PatternsRead(uint64_t track, double from, double to, bool withSteps, host::Bars& bars);
    bool next();                        // reads one more; false = there is none left
    void onto(Json& reply);             // "patterns", and how much is left out

private:
    struct Played {
        int number = 0;
        Json events = Json::array();
    };
    uint64_t track_ = 0;
    bool withSteps_ = true;
    std::vector<Played> played_;
    size_t at_ = 0, steps_ = 0;         // read so far
    int moreEvents_ = 0, short_ = 0;    // left out
    Json patterns_ = Json::array();
};

} // namespace cunductor::requests
