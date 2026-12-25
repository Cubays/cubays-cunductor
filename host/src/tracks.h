// Reading tracks and what sits on them, for every request that names one.
#pragma once
#include <vector>

#include "cunductor/context.h"
#include "internal.h"

namespace cunductor::host {

// A track of the project, whether he sees it now or not. On a core that cannot tell of the others: those he sees.
struct TrackRow {
    CuTrack track = nullptr;
    CuTrackInfo info{};
    std::string name;
    int parent = -1;                // index of the folder it lies in, always before it
    int number = 0;                 // from here on see Track
    bool hidden = false, inClosedFolder = false, closed = false, stack = false;
    int layer = 0;                  // 1.. = its place among the tracks its stack plays
    bool layerOff = false;
    int holds = 0;
    bool upper = false;
};
std::vector<TrackRow> readRows();
Track describe(const std::vector<TrackRow>& all, size_t row);

std::vector<CuTrack> listTracks();                      // those he sees
bool trackInfo(CuTrack t, CuTrackInfo& out);            // from here on: any track of the project
std::string trackName(CuTrack t);
bool isThere(CuTrack t);
Plugin describePlugin(uint64_t device);

// One that is not selected is watched for the length of the call.
TrackPlugins readPlugins(CuTrack t, const CuTrackInfo& info);

} // namespace cunductor::host
