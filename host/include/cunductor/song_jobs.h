// An audio file onto a track, and a range of the song into a WAV file. Both go on after the call has returned, one at a
// time in all of Cubase. UI thread.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "cunductor/song.h"
#include "cunductor/song_service.h"

namespace cunductor::host {

struct SongJob {
    bool done = false;              // then what follows is filled in
    Outcome outcome;
    uint64_t track = 0;             // import: the track it is on; 0 = it went well, but which one it is cannot be told
    double seconds = 0;             // render: the length of the file
    int sampleRate = 0, channels = 0;
    int mutedTracks = 0;            // render: named tracks that are muted and so not in the file
    std::vector<uint64_t> others;   // render of named tracks: these were heard with them
    std::string file;               // render: where the file is, "" = there is none
    uint32_t ticket = 0, number = 0;    // ours and the core's
};
using SongJobRef = std::shared_ptr<const SongJob>;

// AsCubase: a file that says it is a loop follows the tempo, and Cubase takes many a one-shot for one.
enum class FileTempo { AsCubase, OwnLength, Follows };
// NULL = not started, `refused` says why. track: an audio track, 0 = a new one, called `name`.
SongJobRef importAudio(const std::string& file, uint64_t track, const std::string& name, double startPpq, FileTempo tempo, Outcome& refused);
// tracks empty = the whole mix. file: an absolute .wav path that is not there yet.
SongJobRef render(double startPpq, double endPpq, const std::vector<uint64_t>& tracks, const std::string& file, Outcome& refused);

bool songWorks();                   // an import or a render runs, any mod's
bool ownSongJobRuns();              // ... ours: what Cubase shows meanwhile is its own

} // namespace cunductor::host
