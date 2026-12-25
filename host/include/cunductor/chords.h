// The chords of the Chord track and the tracks that follow it. UI thread. Positions are quarter notes from the start of the project.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/song.h"

namespace cunductor::host {

struct Chord {
    double at = 0;                  // it holds up to the next one
    int root = 0, bass = 0;         // 0 is C
    uint32_t notes = 0;             // above the root, see CuGlbChord; 0 = no chord from here on
    std::string name;               // "Am7", "G/B", "N.C.": chordCalled() makes the same chord of it
};
std::optional<std::vector<Chord>> readChords();             // from the left; empty without a Chord track; none = they cannot be read
std::optional<Chord> chordCalled(const std::string& text);  // "Am7", "G/B", "N.C."; none = not understood. Its name is `text`

// In an open edit. The chords from `from` to before `to` are these from now on, and nothing around them changes. One that is there
// already keeps its voicing. others: the tracks that follow and have other notes now.
Outcome writeChords(double from, double to, const std::vector<Chord>& chords, std::vector<uint64_t>& others);

enum class Follow { Off, Chords, Scales, Root, ChordsAndScales, Voicings, SingleVoice };
Follow followOf(uint64_t track);
bool anyFollows();                  // cheap: without asking each track

} // namespace cunductor::host
