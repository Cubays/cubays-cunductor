// The pattern events of a track and the patterns they play (Cubase's Pattern Editor). They are only read. UI thread.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace cunductor::host {

std::string patternsMissing();          // "" = they can be read here, else why not

struct PatternEvent {
    double start = 0, end = 0;          // quarter notes in the project
    int pattern = 0;                    // from 0
    bool muted = false, selected = false;
};
// By their start. None too for a track that cannot have any.
std::vector<PatternEvent> patternEventsOf(uint64_t track);

struct PatternStep {                    // one that starts a note
    int step = 0;                       // from 0
    int length = 1;                     // steps that are tied together
    int velocity = 0, repeats = 1;
    double variance = 0;                // -1..1
    double probability = 1, gate = 1;   // 0..1
    double offset = 0;                  // quarter notes
};
enum class PatternWay { Forward = 0, Backward = 1, Alternating = 2 };
struct PatternLane {
    int pitch = 0;
    std::string name;                   // of the sound, "" = Cubase shows the pitch
    int steps = 0;
    double step = 0.25;                 // the length of one, quarter notes
    bool fits = false;                  // its steps share the length of the pattern
    double swing = 0;                   // 0..1
    double offset = 0;                  // quarter notes
    PatternWay way = PatternWay::Forward;
    bool muted = false, solo = false, silent = false;       // silent: muted, or another one is solo
    std::vector<PatternStep> on;
};
struct PatternCurve {                   // a lane for automation or a controller
    std::string name;
    int controller = -1;                // -1 = automation of a parameter
    int lane = -1;                      // that it is for, -1 = all of the pattern
    int used = 0;                       // steps with a value of their own
};
struct Pattern {
    std::string name;
    bool drum = false;
    int steps = 0;
    double step = 0.25;                 // quarter notes
    double swing = 0;                   // of its curves, as the way; the lanes have their own
    PatternWay way = PatternWay::Forward;
    std::vector<PatternLane> lanes;     // from the top
    std::vector<PatternCurve> curves;
};
std::optional<Pattern> readPattern(uint64_t track, int pattern);        // none = there is no such one

} // namespace cunductor::host
