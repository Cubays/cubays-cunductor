// Where in the song a mixer channel goes over 0 dB while the song plays. Cubase's own meters tell it; nothing is played, stopped or reset
// for it. One watch for the whole mod: the next one takes its place. UI thread.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "cunductor/words.h"

namespace cunductor::host {

std::string metersMissing();                // "" = levels can be watched here, else why not

bool hasLevel(uint64_t channel);            // a MIDI channel, a VCA fader and a track that is switched off have none
constexpr int kMostWatchMinutes = 60;
Words watchLevels(const std::vector<uint64_t>& channels, double seconds);       // "" = it runs
void endLevelWatch();                       // what it saw stays

struct Over {                               // a stretch of the song in which the channel was over 0 dB again and again
    double from = 0, to = 0;                // quarter notes
    double db = 0;                          // the highest in it
    int times = 0;
    bool playing = true;                    // false: Cubase stood still, and the place is where the cursor was
};
struct Watched {
    uint64_t channel = 0;
    bool moved = false;                     // its meter has shown something
    double highest = 0;                     // dB, of all sides
    std::vector<Over> overs;                // as they happened: a place that was played twice is there twice
    int dropped = 0;                        // so many more, all of them lower
    bool beforeFader = false;               // he has the meters at the input: the fader is not in it
};
struct LevelWatch {
    enum class State { None, Running, Stopped, TimeOver, OtherProject } state = State::None;
    double seconds = 0;                     // it has run
    std::vector<Watched> channels;
};
LevelWatch readLevelWatch();

} // namespace cunductor::host
