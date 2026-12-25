// Tracks of the open project by id, and new ones. UI thread. The changes only within an edit, see song.h.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "cunductor/context.h"
#include "cunductor/parameter.h"
#include "cunductor/song.h"

namespace cunductor::host {

Found findTrack(std::string_view id, uint64_t& track);
std::string trackId(uint64_t track);
std::optional<Track> readTrack(uint64_t track);     // none = Cubays cannot say what it is
TrackPlugins pluginsOf(uint64_t track);

// Without an instrument, an effect, a sound, or channels that a VCA moves.
enum class NewTrack { Instrument, Midi, Audio, Sampler, Group, Fx, Vca, Folder };
struct NewTrackAt {
    uint64_t above = 0, folder = 0;                 // right above that track, in the same folder; else at the end of that folder
    bool top = false;                               // at the end of the list, in no folder: else a group, FX or VCA track goes into the one Cubase keeps for its kind
    int channels = 0;                               // of an audio track: 1, 2 or 6 (5.1); 0 = as Cubase makes it
};
std::string placesMissing();                        // "" = every kind can be made and put anywhere, else only MIDI and instrument tracks, at the end
// Cubays' own list and the mixer know it from the next UI turn on. `madeFolder`: the one for its kind, when Cubase had to make that
// for it, else 0.
Outcome createTrack(NewTrack type, const std::string& name, uint64_t& track, const NewTrackAt& at = {}, uint64_t* madeFolder = nullptr);
Outcome renameTrack(uint64_t track, const std::string& name);       // readTrack knows it from the next UI turn on
// Directly above another one in the same folder; 0 = to the end. Cubays' own list knows it from the next UI turn on.
Outcome moveTrack(uint64_t track, uint64_t above);
// The same with its folder: right above a track that lies in `folder`, or with 0 at the end of it; folder 0 = in none.
Outcome placeTrack(uint64_t track, uint64_t folder, uint64_t above);
Outcome deleteTrack(uint64_t track);                // with all that is on it; a folder only when nothing is in it

} // namespace cunductor::host
