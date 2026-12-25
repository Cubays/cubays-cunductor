// The tracks of the project and their plug-ins. UI thread; reads take as many turns as they need (see Turn).
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "cunductor/context.h"
#include "cunductor/routing.h"
#include "cunductor/song.h"
#include "cunductor/strip.h"

namespace cunductor::host {

// What became of one UI turn of a read.
enum class Turn {
    Again,          // call turn() in a later UI turn
    Done,
    Changed,        // the project or its track list changed on the way: begin again
    UnknownId,
    OldId,          // from before a project switch or a reload of the mod
    Gone,           // the plug-in or parameter was there and is not any more
    NoParams,       // the plug-in shows Cubase no parameters
};

struct ProjectQuery {
    std::string find;               // every word must be in the track's name, upper and lower case the same; "" = all
    int firstRow = 1;
    int max = 50;
};

struct TrackMix {
    std::string volume, pan;        // as Cubase shows them; "" = it has none, or not one number
    bool mute = false;              // his own
    bool mutedBySolo = false;
    bool solo = false;
};
std::optional<TrackMix> readTrackMix(uint64_t track);           // none = no mixer channel, or a track made in this UI turn

struct ProjectTrack {
    Track track;
    bool selected = false;
    TrackPlugins plugins;
    std::optional<TrackMix> mix;    // none = no mixer channel
    int parts = -1;                 // MIDI parts, -1 = a kind of track without
    std::optional<Destination> output;                      // none = it has none to choose
    std::vector<std::pair<int, Send>> sends;                // those that go somewhere, with their number from 1
    uint64_t handle = 0;
    StripInUse strip;
    int audioEvents = -1;           // and audio parts; -1 = no audio track
    std::vector<std::string> modulators;                    // their names, in the order of the slots
};

constexpr int kMostInstead = 200;

struct Project {
    std::string name;               // see host::projectName
    std::optional<Song> song;       // none = its time cannot be read here
    int listedTracks = 0;           // all of the project
    int outOfSight = 0;             // of them: hidden, or in a closed folder
    int matching = 0;               // from firstRow on
    int nextRow = 0;                // where to go on, 0 = nothing left
    std::vector<ProjectTrack> tracks;
    std::vector<Track> folders;     // those that `tracks` lie in and that are not among them, from the top
    std::vector<Track> instead;     // find is in no name: what there is, from the top, at most kMostInstead
    std::vector<Plugin> rack;       // F11 rack instruments; only with the first row
};

struct TrackRow;

class ProjectReader {
public:
    // each: called for every track right after it was read, in the same turn, so that what it reads counts there.
    using Each = std::function<void(const ProjectTrack&)>;
    explicit ProjectReader(ProjectQuery q, Each each = {}) : query_(std::move(q)), each_(std::move(each)) {}
    Turn turn();
    const Project& result() const { return out_; }

private:
    ProjectQuery query_;
    Each each_;
    Project out_;
    std::shared_ptr<const std::vector<TrackRow>> rows_;     // as they were in the first turn
    uint32_t session_ = 0;
    int cursor_ = -1;               // next index to look at, -1 = not begun
};

} // namespace cunductor::host
