// The tempo of the song. UI thread. Positions are quarter notes from the start of the project.
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "cunductor/song.h"

namespace cunductor::host {

std::string globalMissing();        // "" = tempo, time signatures, markers, chords and sections can be read and written here, else why not

struct TempoPoint {
    double at = 0, bpm = 0;
    bool ramp = false;              // the tempo goes in a line from the point before to this one; else it jumps here
};
struct Tempo {
    bool on = false;                // the Tempo track; off: the whole song plays in `fixed` and the points are not heard
    double fixed = 0;
    std::vector<TempoPoint> points; // from the left, the first one at the start of the project
    double least = 0, most = 0;     // what Cubase takes
};
std::optional<Tempo> readTempo();

// In an open edit. The points from `from` to before `to` are these from now on, and nothing around them changes.
Outcome writeTempo(double from, double to, const std::vector<TempoPoint>& points);
Outcome switchTempoTrack(bool on);
Outcome setFixedTempo(double bpm);  // while the Tempo track is off

std::optional<double> secondsAt(double ppq);    // from the start of the project, as the tempo is now
std::optional<double> placeAt(double seconds);  // the other way round

} // namespace cunductor::host
