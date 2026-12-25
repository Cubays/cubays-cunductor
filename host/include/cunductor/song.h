// The open project's time, and the one way to edit its tracks, parts and notes: an edit is open from openEdit to closeEdit,
// within one UI turn, and all of it is done or nothing. UI thread. Positions and lengths are quarter notes from the start of the
// project.
#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/words.h"

namespace cunductor::host {

struct Outcome {
    bool ok = false;
    Words why;                      // in words for him, without a full stop
    bool left = false;              // of closeEdit: it could not be taken back, some of it may be in the project
    bool later = false;             // nothing was done, and it can be done once he has ended what `why` names
};

std::string arrangeMissing();       // "" = tracks, parts and notes can be read and edited here, else why not

struct Song {
    uint64_t id = 0;                // the core's own for the active project
    int firstBar = 1, lastBar = 1;  // as Cubase counts them; the last one that still starts inside the project
    double length = 0;
    double bpm = 0;                 // at the start
    bool fixedTempo = false;
    int beats = 4, unit = 4;        // the time signature at the start
};
std::optional<Song> readSong();

// Rounding of Cubase between what is written and what is read.
constexpr double kSamePlace = 1e-4;

struct Signature {
    int bar = 1;                    // it holds from the start of this bar, as Cubase counts them
    int beats = 4, unit = 4;
    double at = 0;                  // where that bar starts, in quarter notes
};

struct Bar {
    int number = 1;
    double start = 0, length = 4;
    int beats = 4, unit = 4;        // its time signature
    std::shared_ptr<const bool> ours = nullptr;     // of a task's steps, true: one of them changes the time signatures and answers for them

    double at(double beat) const { return start + (beat - 1) * 4 / unit; }
    double beatAt(double place) const { return (place - start) * unit / 4 + 1; }
    bool has(double beat) const { return beat >= 1 && at(beat) < start + length - kSamePlace; }
    bool holds(double place) const { return place > start - kSamePlace && place < start + length - kSamePlace; }
};

// The bars of the open project, each asked for once. For the length of one read or check.
class Bars {
public:
    Bars() = default;
    explicit Bars(std::shared_ptr<bool> ours) : ours_(std::move(ours)) {}       // see Bar::ours

    // From here on the bars as they are once a step has written these, from the left and the first one at the start of the project.
    void count(std::vector<Signature> signatures);

    std::optional<Bar> number(int number);      // none = before the start of the project
    std::optional<Bar> around(double place);

private:
    std::optional<Bar> planned(const Signature& in, int number) const;

    std::map<int, Bar> known_;
    int last_ = 0;
    std::vector<Signature> plan_;               // empty = as the project has them
    std::shared_ptr<bool> ours_;
};

// Why nothing can be edited at the moment, "" = it can. Not for what is over in a moment, see notNow().
Words cannotEdit(uint64_t song);

Outcome openEdit(uint64_t song);
// The edit becomes one row of Cubase's Edit History. row: for undoTo() of edit_history.h, 0 = there is none.
Outcome closeEdit(const std::string& title, uint64_t& row);
bool dropEdit();                    // as if it had never been opened; false = some of it may be left in the project
bool isNewestEdit(uint64_t row);    // false also when it is not known

} // namespace cunductor::host
