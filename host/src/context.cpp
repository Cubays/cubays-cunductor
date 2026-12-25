#include "cunductor/context.h"

#include <algorithm>

#include "cunductor/audio_event.h"
#include "cunductor/host.h"
#include "cunductor/song_part.h"
#include "cunductor/song_track.h"
#include "selection.h"
#include "tracks.h"

namespace cunductor::host {
namespace {
constexpr int kMaxSelected = 32;
}

Context readContext()
{
    Context c;
    c.projectName = projectName();

    const std::vector<TrackRow> tracks = readRows();
    std::vector<Row> rows;
    for (const TrackRow& t : tracks) rows.push_back({ t.track, (t.info.flags & CU_TRACK_SELECTED) != 0 });

    CuTrack active = H->activeTrack();
    Choice choice = choose(rows, active, active && !trackName(active).empty());
    c.selection = choice.selection;
    c.listedTracks = (int)tracks.size();
    c.selectedCount = choice.count;
    if (c.selection == Selection::Changing) return c;

    for (int i : choice.rows)
        if ((int)c.selected.size() < kMaxSelected) c.selected.push_back(describe(tracks, (size_t)i));
    CuTrackInfo hidden{};           // an older core tells nothing of a track he does not see, but the active track always has a channel
    hidden.flags = CU_TRACK_HAS_INSERTS;
    if (choice.hidden && (int)c.selected.size() < kMaxSelected) c.selected.push_back({ trackId((uint64_t)(uintptr_t)active), trackName(active), "unknown" });
    const std::vector<uint64_t> parts = selectedParts();
    c.selectedParts = (int)parts.size();
    for (uint64_t id : parts)
        if (const auto p = (int)c.parts.size() < kMaxSelected ? readPart(id) : std::nullopt) c.parts.push_back({ partId(id), p->name, trackId(p->track) });
    const std::vector<uint64_t> events = selectedEvents();
    c.selectedEvents = (int)events.size();
    for (uint64_t id : events)
        if (const auto e = (int)c.events.size() < kMaxSelected ? readEvent(id) : std::nullopt) c.events.push_back({ eventId(id), e->name, trackId(e->track) });
    if (c.selection == Selection::Track) c.plugins = readPlugins(active, choice.hidden ? hidden : tracks[(size_t)choice.rows[0]].info);
    return c;
}

} // namespace cunductor::host
