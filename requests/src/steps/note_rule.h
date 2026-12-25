// Which notes of a part a step means, and what notes.change does to them: one rule for one note or for many.
#pragma once
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/json.h"
#include "cunductor/song.h"
#include "cunductor/song_part.h"
#include "cunductor/words.h"

namespace cunductor::requests {

// All that is given has to fit; nothing given = every note of the part. One outside the part's borders is meant only when the
// list names it.
struct NoteWhich {
    double from = -std::numeric_limits<double>::infinity(), to = std::numeric_limits<double>::infinity();
    int lowest = 0, highest = 127;
    int channel = -1;                           // from 0
    bool selected = false;                      // only what he has selected
    struct One { int pitch; double start; };
    std::vector<One> ones;                      // empty = no list was given

    bool takes(const host::Note& n, double partStart, double partEnd) const;
    std::vector<host::Note> of(const std::vector<host::Note>& all, double partStart, double partEnd) const;
};
// "" = `out` is it. One of the list that is not among `all` is an error.
std::string readWhich(const Json& args, const std::vector<host::Note>& all, host::Bars& bars, NoteWhich& out);

struct NoteRule {
    std::optional<int> pitch, velocity, channel;
    int transpose = 0, louder = 0;
    std::optional<double> start;                // quarter notes, of a single note
    std::optional<double> length;               // in beats, as the next two
    double later = 0;
    double grid = 0;                            // quarter notes
    std::string gridName;
    int randomVelocity = 0;
    double randomStart = 0;

    unsigned fields() const;                    // host::NoteField
    // Changes them; the same notes come out the same every time. "" = done, else why not: only what the project cannot hold.
    // Chance takes no note out of its part.
    Words apply(std::vector<host::Note>& notes, double partStart, double partEnd, double projectEnd, host::Bars& bars) const;
};
std::string readRule(const Json& args, host::Bars& bars, NoteRule& out);

// "C2 to G3, velocity 60 to 100": what `fields` names, for him.
Words wordsFor(const std::vector<host::Note>& notes, unsigned fields, host::Bars& bars);
constexpr unsigned kEveryField = host::kPitch | host::kVelocity | host::kChannel | host::kStart | host::kLength;
// The same notes for the client, in the keys of notes.write: {"notes":[[pitch, bar, beat, length in beats, velocity], ..],"channel"},
// the channel where all have the same one that is not the first.
std::string notesRecord(const std::vector<host::Note>& notes, host::Bars& bars);

} // namespace cunductor::requests
