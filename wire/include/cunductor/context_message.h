// The results of the requests "hello" (which project is this, for choosing between several Cubase) and "context" (the
// selected track and its plug-ins).
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "cunductor/json.h"

namespace cunductor {

struct HelloMessage {
    std::string projectName;                // as Cubase shows it; "" = no project
};

struct TrackMessage {
    std::string id;                         // for this Cubase session only
    std::string name;
    std::string type;                       // audio, instrument, midi, sampler, drum, group, fx, vca, folder, instrument_stack, other
    int position = 0;                       // place among all tracks of the project from the top, from 1; 0 = not known
    bool enabled = true;
    int number = 0;                         // the one Cubase shows in front of the name; 0 = none
    std::string folder;                     // id of the folder or stack it lies in, "" = in none
    bool hidden = false, inClosedFolder = false;        // why the user does not see it
    bool isFolder = false;                  // a folder or a stack: the next two count
    bool closed = false;
    int holds = 0;                          // tracks in it, also those in folders in it
    bool upper = false;                     // in the upper part of a divided track list
    struct Layer { std::string id, name; bool on = true; };
    std::vector<Layer> plays;               // of a stack: the tracks that sound with its own MIDI parts
};

struct PluginMessage {
    std::string id;                         // "" = this one cannot be asked about
    std::string name;
    int slot = 0;                           // insert slot from 1; 0 = an instrument, which has no state of its own here
    bool active = true;
    bool bypassed = false;
};

struct PartMessage {                        // or an audio event
    std::string id, name;
    std::string track;                      // its id
};

struct ContextMessage {
    // What is selected: "track" (its plug-ins filled), "not_covered" (one track without readable plug-ins: MIDI, folder, disabled
    // ...), "several", "none", "no_tracks" (no project open, or an empty one).
    std::string selection;
    std::string projectName;
    int listedTracks = 0;
    int selectedCount = 0;                  // may be more than selected.size(): the list is capped
    std::vector<TrackMessage> selected;
    std::optional<PluginMessage> instrument;
    std::vector<PluginMessage> inserts;     // the used slots only
    int selectedParts = 0;                  // MIDI parts selected in the project window; the list is capped too
    std::vector<PartMessage> parts;
    int selectedEvents = 0;                 // audio events and audio parts, the same way
    std::vector<PartMessage> events;
    Json pointing;                          // what he points at (requests/src/pointing.h); null = nothing was read
};

Json toJson(const HelloMessage& m);
Json toJson(const TrackMessage& m);
Json toJson(const PluginMessage& m);
Json toJson(const PartMessage& m);
Json toJson(const ContextMessage& m);
bool fromJson(const Json& j, HelloMessage& out);        // false = not such a message
bool fromJson(const Json& j, ContextMessage& out);

} // namespace cunductor
