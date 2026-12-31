// What of his can be on a track or in a part while the other reads show nothing of it. UI thread. For each answer Cubase writes the
// whole object out, some milliseconds for a long part: only for the one that is about to be deleted or written into.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace cunductor::host {

enum class Answer { No, Yes, Unknown };

// More in the part than plain notes: controllers, a mute, a transposition ...
Answer partHoldsMore(uint64_t part);
// More on the track than its MIDI parts, plug-ins, volume, pan and mute: automation, sends, EQ, pattern events ... Unknown for a
// track that was made less than a second ago, not by createTrack, or before another project was active. `first` = where in Cubase's own
// picture of the track the first of it lies, "channel/SendFolder/Slot[0]/Volume/Value".
Answer trackHoldsMore(uint64_t track, std::string* first = nullptr);
// As partHoldsMore, but controllers do not count: Unknown where Cubays does not say.
Answer partHoldsHidden(uint64_t part);

// One number for everything Cubase would save of the part, or of all that lies on the track in its active version, audio too: the
// same one later = nobody has changed it. None = it cannot be told.
std::optional<uint64_t> printOfPart(uint64_t part);
std::optional<uint64_t> printOfTrack(uint64_t track);

// Shared copies: what is written into one is in all of them.
struct Copies {
    Answer shared = Answer::Unknown;
    int places = 0;                 // with this one; 0 = Cubays does not say how many

    bool operator==(const Copies&) const = default;
};
Copies copiesOf(uint64_t part);

// Which parts those are. Cubays only counts them: they are the ones that hold the very same notes, so one without notes finds none, and
// one in a version of its track that is not active is not found.
class SharedParts {
public:
    SharedParts();
    bool next();                                // looks through one more track; false = that was all
    std::vector<uint64_t> of(uint64_t part);    // the others, from the top

private:
    std::vector<uint64_t> tracks_;
    size_t at_ = 0;
    struct One { uint64_t part; int notes; uint64_t first = 0; };       // its first note, once it was asked for
    std::vector<One> all_;
};

std::optional<int> expressionNotes(uint64_t part);      // how many of its notes have Note Expression, articulations not counted (see expression.h); none = it cannot be told

} // namespace cunductor::host
