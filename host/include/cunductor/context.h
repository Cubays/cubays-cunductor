// What is selected in Cubase, and the plug-ins of the selected track. UI thread.
#pragma once
#include <optional>
#include <string>
#include <vector>

namespace cunductor::host {

struct Track {
    std::string id;                 // for this Cubase session only, see session_ids.h
    std::string name;
    const char* type = "other";
    int position = 0;               // place among all tracks of the project from the top, from 1, also those not in sight; 0 = not known
    bool enabled = true;
    int number = 0;                 // what Cubase shows in front of the name; 0 = nothing (a plain folder, a marker track ..), or not known
    std::string folder;             // id of the folder or stack it lies in; "" = in none
    bool hidden = false;            // he hid it, or a folder it lies in
    bool inClosedFolder = false;    // ... and this is only his view: closed folders above it
    bool isFolder = false;          // a folder, or an instrument stack
    bool closed = false;            // of a folder
    int holds = 0;                  // of a folder: the tracks in it, also those in folders in it, folders not counted
    bool upper = false;             // he has divided the track list, and this one is in the upper part
    struct Layer { std::string id, name; bool on = true; };
    std::vector<Layer> plays;       // of an instrument stack: the tracks that sound with its own parts; off = muted in the stack
};

struct Plugin {
    std::string id;
    std::string name;
    int slot = 0;                   // insert slot from 1; 0 = an instrument
    bool active = true;
    bool bypassed = false;
};

struct TrackPlugins {
    bool read = true;               // false = Cubays could not look at this track
    std::optional<Plugin> instrument;
    std::vector<Plugin> inserts;    // the used slots only
};

enum class Selection {
    Track,          // one track, its plug-ins were read
    NotCovered,     // one track without readable plug-ins (MIDI, folder, disabled ...)
    Several,        // nothing was read from any of them
    None,
    NoTracks,       // no project open, or one without visible tracks
    Changing,       // the core is between two states: ask again in a moment
};

struct SelectedPart {              // or an audio event
    std::string id, name, track;    // the track's id
};

struct Context {
    Selection selection = Selection::None;
    std::string projectName;        // see host::projectName
    int listedTracks = 0;           // all of the project
    int selectedCount = 0;
    std::vector<Track> selected;    // at most 32
    TrackPlugins plugins;
    int selectedParts = 0;
    std::vector<SelectedPart> parts;                // at most 32, MIDI parts
    int selectedEvents = 0;
    std::vector<SelectedPart> events;               // at most 32, audio events and audio parts
};

Context readContext();

} // namespace cunductor::host
