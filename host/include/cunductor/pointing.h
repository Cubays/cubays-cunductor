// What he points at in Cubase: the cursor, the locators, a range, what is selected. UI thread. Reading only.
// Places are quarter notes from the start of the project.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace cunductor::host {

struct Stretch {
    double start = 0, end = 0;

    bool empty() const { return !(end > start); }
    void take(const Stretch& other);        // both of them and what lies between
};

struct Pointed {                            // what is selected of one kind
    int count = 0;
    Stretch at;                             // from the first to the last of them
};

struct PointedAudio {
    uint64_t track = 0;
    std::string name;
    Stretch at;
};

struct NotesIn {
    uint64_t part = 0;
    int count = 0;
};

struct Pointing {
    std::optional<double> cursor;
    std::optional<Stretch> locators;        // the left one is the start, also when he has turned them round
    bool cycle = false;
    std::optional<Stretch> range;           // of the Range Selection tool in the project window
    std::vector<uint64_t> rangeTracks;      // from the top; with a folder those inside it too
    std::vector<uint64_t> editedParts;      // that an edit in the open Key Editor changes, the active one first
    std::optional<Stretch> editorRange;     // of the same tool there
    Pointed parts;                          // MIDI parts
    Pointed audio;                          // audio events and audio parts
    std::vector<PointedAudio> audioList;    // at most 32 of them
    Pointed notes;                          // in editedParts. What is selected in a part without an open editor is left over from before
    std::vector<NotesIn> notesIn;           // the parts that have some of them
    bool complete = true;                   // false = this core cannot tell all of it
};
Pointing readPointing();

} // namespace cunductor::host
