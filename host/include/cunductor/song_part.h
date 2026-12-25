// MIDI parts and their notes. UI thread. The changes only within an edit, see song.h.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "cunductor/parameter.h"
#include "cunductor/song.h"

namespace cunductor::host {

enum class Holds { Parts, NoParts, Gone };          // NoParts: a kind of track without MIDI parts
Holds holdsParts(uint64_t track);
std::vector<uint64_t> partsOf(uint64_t track);      // from the left
std::optional<int> partCount(uint64_t track);       // -1 = a kind of track without MIDI parts, none = the track is gone
std::vector<uint64_t> selectedParts();              // by him, in the project window

struct Part {
    uint64_t track = 0;
    double start = 0, end = 0;
    int notes = 0;                                  // also those outside its borders
    bool locked = false, muted = false;
    std::string name;
    bool selected = false;
};
Found findPart(std::string_view id, uint64_t& part);
std::string partId(uint64_t part);
std::optional<Part> readPart(uint64_t part);        // none = it is not in the project
bool isCalled(const Part& part, const std::string& name);       // Part::name can be the beginning of a very long one

struct Note {
    uint64_t id = 0;
    double start = 0, length = 0;
    int pitch = 0, velocity = 0;
    int channel = 0;                                // from 0
    bool muted = false;
    bool selected = false;                          // by him, in the open editor
};
std::vector<Note> notesOf(uint64_t part);           // from the left

Outcome createPart(uint64_t track, double start, double end, const std::string& name, uint64_t& part);
Outcome deletePart(uint64_t part);
struct PartChange {                                 // what is not given stays
    std::optional<double> start, end;               // only the start: it moves with all that is in it
    std::optional<std::string> name;
    std::optional<bool> muted;
};
Outcome changePart(uint64_t part, const PartChange& change);
// A copy of its own with all that is in it, controllers too; its name stays.
Outcome copyPart(uint64_t part, uint64_t track, double start, uint64_t& copy);
// Both halves are new ones, with new notes; a note across the cut goes as Cubase's preference says.
Outcome cutPart(uint64_t part, double at, uint64_t& before, uint64_t& after);
// One new part of several of a track, over the gaps too, called as the first from the left.
Outcome glueParts(const std::vector<uint64_t>& parts, uint64_t& whole);
// The same track, any place behind the part. shared: a change in one of the two shows in the other.
Outcome repeatPart(uint64_t part, double start, bool shared, uint64_t& copy);
Outcome addNotes(uint64_t part, std::vector<Note>& notes);          // fills in the ids; one that has an id is that note again
enum NoteField : unsigned { kPitch = 1, kVelocity = 2, kChannel = 4, kStart = 8, kLength = 16 };
Outcome changeNotes(uint64_t part, const std::vector<Note>& notes, unsigned fields);     // by their ids; the other fields stay
Outcome deleteNotes(uint64_t part, const std::vector<uint64_t>& ids);

} // namespace cunductor::host
