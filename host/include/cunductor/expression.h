// How notes are played: Note Expression, the expression map of a track and the articulations it offers. UI thread. The changes only
// within an edit, see song.h.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/song.h"

namespace cunductor::host {

std::string expressionMissing();        // "" = all of this can be read and written here, else why not

// ---- Note Expression. Values are Cubase's own, 0..1; positions quarter notes from the start of the note.
enum class ExpressionKind { Cc = 1, PitchBend = 2, Aftertouch = 3, PolyPressure = 4, Instrument = 5 };
struct ExpressionKey {
    ExpressionKind kind = ExpressionKind::Cc;
    int number = 0;                     // the controller, or the instrument's own number; else 0
    bool operator==(const ExpressionKey&) const = default;
};
// Of the instrument's own numbers these mean the same everywhere.
constexpr ExpressionKey kVolumeExpression{ ExpressionKind::Instrument, 0 }, kTuningExpression{ ExpressionKind::Instrument, 2 };

struct Expression {                     // one that the instrument of a track offers
    ExpressionKey key;
    std::string name, shortName, unit;
    bool bipolar = false;               // 0.5 is the middle
    bool once = false;                  // one value for the whole note
    bool stepped = false;               // a switch, or a few values
};
std::vector<Expression> expressionsOf(uint64_t track);

struct ExpressionPoint {
    double at = 0, value = 0;
    bool line = false;                  // to the next one; only for writing: Cubase makes many points of it
};
struct ExpressionCurve {
    ExpressionKey key;
    std::vector<ExpressionPoint> points;
};
struct Mark {                           // an articulation of the map, by what stays when the map is changed
    int group = 0;
    std::string name;
    bool operator==(const Mark&) const = default;
};
struct Played {                         // one note
    std::vector<ExpressionCurve> curves;
    double release = 0;                 // its release part, from the end of the note on
    std::vector<Mark> marks;            // its own; those of a range are not here
};
bool samePoints(const std::vector<ExpressionPoint>& a, const std::vector<ExpressionPoint>& b);
// One for each of them; none = the note is not in the part.
std::vector<std::optional<Played>> played(uint64_t part, const std::vector<uint64_t>& notes);
Outcome writeCurve(uint64_t part, uint64_t note, const ExpressionKey& key, const std::vector<ExpressionPoint>& points);     // without points it goes
// Only what is different is written. One for each of them.
Outcome playLike(uint64_t part, const std::vector<uint64_t>& notes, const std::vector<Played>& like);

// ---- expression maps, by their names
struct Articulation {
    Mark mark;
    int number = 0;                     // its place in the map
    bool direction = false;             // holds for a range of the part, else for single notes
    std::string text;                   // as it stands in the score, "" = a symbol
    std::string groupName;
};
struct MapSlot {                        // what Cubase sends for some of them
    std::string name;
    std::vector<int> articulations;     // their numbers
    int key = -1;                       // that switches to it, -1 = none
    bool keyIsProgram = false;
    std::vector<std::vector<int>> messages;     // [status, data, data]
};
std::vector<std::string> mapNames();                            // of the project
std::optional<std::string> mapOfTrack(uint64_t track);          // none = it has none, or cannot have one
std::vector<Articulation> articulationsOf(const std::string& map);
std::vector<MapSlot> slotsOf(const std::string& map);
Outcome loadMap(const std::string& file, std::string& name);    // into the project; `name`: what it is called there
Outcome setMap(uint64_t track, const std::string& map);         // "" = none
Outcome setMark(uint64_t part, const std::vector<uint64_t>& notes, const Mark& mark);
Outcome clearMarks(uint64_t part, const std::vector<uint64_t>& notes, int group);          // -1 = of every group

// ---- articulations that hold for a range
struct Held {
    double at = 0;                      // in the project
    std::string name;                   // "" = none of the group
};
// What holds from `from` to before `to`: the first one at `from`, then where it changes.
std::vector<Held> heldIn(uint64_t part, int group, double from, double to);
// A part further behind on the track with another one of `group` in that range, mostly hidden before its start: nothing can be set
// there. none = it can.
struct InTheWay { std::string part; Held held; bool hidden = false; };
std::optional<InTheWay> inTheWay(uint64_t part, int group, const std::string& name, double from, double to);
Outcome setHeld(uint64_t part, int group, const std::string& name, double from, double to);     // "" = none of the group

std::optional<int> articulatedNotes(uint64_t part);             // how many of its notes have an articulation of their own; none = it cannot be told

} // namespace cunductor::host
