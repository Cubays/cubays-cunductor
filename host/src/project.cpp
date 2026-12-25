#include "cunductor/project.h"

#include <algorithm>

#include "cunductor/audio_event.h"
#include "cunductor/host.h"
#include "cunductor/mixer.h"
#include "cunductor/modulation.h"
#include "cunductor/song_part.h"
#include "plugins_api.h"
#include "cunductor/slice.h"
#include "text.h"
#include "tracks.h"

namespace cunductor::host {

static std::optional<TrackMix> mixOf(uint64_t channel)
{
    if (!channel) return std::nullopt;
    TrackMix m;
    MixState s;
    if (readMixValue(channel, MixValue::Volume, s) == MixRead::Ok) m.volume = s.text;
    if (readMixValue(channel, MixValue::Pan, s) == MixRead::Ok) m.pan = s.text;
    if (readMixValue(channel, MixValue::Mute, s) == MixRead::Ok) m.mute = s.value != 0, m.mutedBySolo = s.mutedBySolo;
    if (readMixValue(channel, MixValue::Solo, s) == MixRead::Ok) m.solo = s.value != 0;
    return m;
}

std::optional<TrackMix> readTrackMix(uint64_t track) { return mixOf(channelOf(track)); }

static std::vector<std::pair<int, Send>> usedSends(uint64_t channel)
{
    std::vector<std::pair<int, Send>> out;
    for (int i = 0, n = sendCount(channel); i < n; ++i)
        if (auto s = readSend(channel, i); s && s->to.kind != Destination::Kind::None) out.push_back({ i + 1, std::move(*s) });
    return out;
}

// The same track, and what is read by its flags is the same too.
static bool same(const TrackRow& a, const TrackRow& b)
{
    return a.track == b.track && !((a.info.flags ^ b.info.flags) & (CU_TRACK_ENABLED | CU_TRACK_HAS_INSERTS));
}

static bool stillSo(const TrackRow& r)
{
    const std::vector<TrackRow> now = readRows();
    return std::any_of(now.begin(), now.end(), [&](const TrackRow& n) { return same(n, r); });
}

Turn ProjectReader::turn()
{
    const bool first = cursor_ < 0;
    if (first) rows_ = std::make_shared<const std::vector<TrackRow>>(readRows());
    const std::vector<TrackRow>& tracks = *rows_;
    if (first) {
        session_ = session();
        cursor_ = query_.firstRow > 1 ? query_.firstRow - 1 : 0;
        out_.name = projectName();
        out_.listedTracks = (int)tracks.size();
        out_.outOfSight = (int)std::count_if(tracks.begin(), tracks.end(), [](const TrackRow& r) { return r.hidden || r.inClosedFolder; });
        out_.song = readSong();
        if (query_.firstRow <= 1)
            for (CuDeviceId id : plugins::rackInstruments()) out_.rack.push_back(describePlugin(id));
    }
    if (session_ != session()) return Turn::Changed;

    Slice slice;
    for (; cursor_ < (int)tracks.size(); ++cursor_) {
        if (slice.over()) return Turn::Again;
        const TrackRow& r = tracks[(size_t)cursor_];
        if (!hasWords(r.name, query_.find)) continue;
        ++out_.matching;
        if ((int)out_.tracks.size() == query_.max) {
            if (!out_.nextRow) out_.nextRow = cursor_ + 1;
            continue;
        }
        const uint64_t handle = (uint64_t)(uintptr_t)r.track, channel = channelOf(handle);
        // A track has its channel while it is switched on. He may switch it off and on again before the end.
        if (((r.info.flags & CU_TRACK_ENABLED) != 0) != (channel != 0) && mixerMissing().empty() && !stillSo(r)) return Turn::Changed;
        ProjectTrack row{ describe(tracks, (size_t)cursor_), (r.info.flags & CU_TRACK_SELECTED) != 0, readPlugins(r.track, r.info), mixOf(channel), -1,
                          outputOf(channel), usedSends(channel), handle, stripInUse(channel), -1, modulatorNames(channel) };
        if (r.info.type == CU_TRACK_AUDIO && audioMissing().empty()) row.audioEvents = (int)eventsOf(handle).size();
        // Last, for the whole row: of a track that is gone nothing answers, and with Undo it is back in the list before the end.
        const std::optional<int> parts = partCount(handle);
        if (!parts) return Turn::Changed;
        row.parts = *parts;
        out_.tracks.push_back(std::move(row));
        if (each_) each_(out_.tracks.back());
    }
    // Rows are only worth something when they all come from one list, and what was read by its flags when those still hold.
    if (const std::vector<TrackRow> now = first ? tracks : readRows(); !std::equal(now.begin(), now.end(), tracks.begin(), tracks.end(), same)) return Turn::Changed;
    for (size_t i = 0; !out_.matching && !query_.find.empty() && i < std::min(tracks.size(), (size_t)kMostInstead); ++i) out_.instead.push_back(describe(tracks, i));
    std::vector<char> wanted(tracks.size());
    for (const ProjectTrack& t : out_.tracks)
        for (int f = tracks[(size_t)t.track.position - 1].parent; f >= 0; f = tracks[(size_t)f].parent) wanted[(size_t)f] = 1;
    for (const ProjectTrack& t : out_.tracks) wanted[(size_t)t.track.position - 1] = 0;
    for (size_t i = 0; i < tracks.size(); ++i)
        if (wanted[i]) out_.folders.push_back(describe(tracks, i));
    if ((int)out_.instead.size() == kMostInstead && (int)tracks.size() > kMostInstead) out_.nextRow = kMostInstead + 1;
    return Turn::Done;
}

} // namespace cunductor::host
