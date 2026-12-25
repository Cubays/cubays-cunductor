#include "tracks.h"

#include "cunductor/track_names.h"

#include <algorithm>

#include "arrange_api.h"
#include "plugins_api.h"

namespace cunductor::host {
namespace {

const char* typeName(int32_t type)
{
    switch (type) {
    case CU_TRACK_AUDIO: return "audio";
    case CU_TRACK_INSTRUMENT: return "instrument";
    case CU_TRACK_MIDI: return "midi";
    case CU_TRACK_SAMPLER: return "sampler";
    case CU_TRACK_DRUM: return "drum";
    case CU_TRACK_GROUP: return "group";
    case CU_TRACK_FX: return "fx";
    case CU_TRACK_VCA: return "vca";
    case CU_TRACK_FOLDER: return "folder";
    default: return "other";
    }
}

bool knowsAllTracks() { return A && CU_SVC_HAS_FN(CuArrangeApi, A, trackListAll); }

uint64_t idOf(CuTrack t) { return (uint64_t)(uintptr_t)t; }

const char* kindOf(const TrackRow& r) { return r.stack ? "instrument_stack" : typeName(r.info.type); }

std::vector<TrackRow> rowsHeSees()
{
    std::vector<TrackRow> all;
    for (CuTrack t : listTracks()) {
        TrackRow r;
        r.track = t;
        if (trackInfo(t, r.info)) r.name = trackName(t), all.push_back(std::move(r));
    }
    return all;
}

} // namespace

std::vector<TrackRow> readRows()
{
    if (!knowsAllTracks()) return rowsHeSees();
    static size_t room = 64;        // one call is enough while the project does not grow
    std::vector<CuArrTrack> got;
    for (;;) {
        got.assign(room, {});
        got[0].structSize = sizeof got[0];
        const int n = A->trackListAll(got.data(), (int)room);
        if (n < 0) return rowsHeSees();
        if ((size_t)n <= room) { got.resize((size_t)n); break; }
        room = (size_t)n + 32;
    }
    std::vector<TrackRow> all;
    for (const CuArrTrack& t : got) {
        const auto in = std::find_if(all.begin(), all.end(), [&](const TrackRow& f) { return t.folder && f.track == t.folder; });
        // Cubase's own folder with the inputs and outputs is in no other: not listed, he does not have it in the list.
        const bool putAway = (t.flags & CU_ARR_TRACK_IO) && !(t.infoFlags & CU_TRACK_LISTED) && in == all.end();
        if (putAway && std::none_of(got.begin(), got.end(), [&](const CuArrTrack& c) { return c.folder == t.track; })) continue;
        TrackRow r;
        r.track = t.track;
        r.info = { sizeof r.info, (int32_t)t.infoFlags, t.colorArgb, (int32_t)t.type };
        r.name = t.nameUtf8;
        r.number = t.number;
        r.hidden = (t.flags & CU_ARR_TRACK_HIDDEN) || putAway;
        r.closed = (t.flags & CU_ARR_TRACK_CLOSED) != 0;
        r.stack = (t.flags & CU_ARR_TRACK_STACK) != 0;
        r.upper = (t.flags & CU_ARR_TRACK_UPPER) != 0;
        r.layer = t.layer;
        r.layerOff = (t.flags & CU_ARR_TRACK_LAYER_OFF) != 0;
        if (in != all.end()) {
            r.parent = (int)(in - all.begin());
            r.hidden |= in->hidden;
            r.inClosedFolder = in->closed || in->inClosedFolder;
        }
        for (int f = t.type == CU_TRACK_FOLDER ? -1 : r.parent; f >= 0; f = all[(size_t)f].parent) ++all[(size_t)f].holds;
        all.push_back(std::move(r));
    }
    return all;
}

std::vector<CuTrack> listTracks()
{
    std::vector<CuTrack> tracks((size_t)std::max(0, H->trackList(nullptr, 0)));
    if (!tracks.empty()) tracks.resize((size_t)std::clamp(H->trackList(tracks.data(), (int)tracks.size()), 0, (int)tracks.size()));
    return tracks;
}

// Every project has at least Cubase's own folder with the inputs and outputs.
bool projectLoads()
{
    CuArrProject p{ sizeof p };
    if (!knowsAllTracks() || A->projectInfo(&p) != CU_ARR_OK) return false;
    const int n = A->trackListAll(nullptr, 0);
    return n == 0 || (n < 0 && rowsHeSees().empty());
}

bool trackInfo(CuTrack t, CuTrackInfo& out)
{
    out = {};
    out.structSize = sizeof out;
    if (H->trackInfo(t, &out)) return true;
    if (!t || !knowsAllTracks()) return false;
    for (const TrackRow& r : readRows())
        if (r.track == t) return out = r.info, true;
    return false;
}

std::string trackName(CuTrack t)
{
    char buf[512]{};
    H->trackName(t, buf, sizeof buf);
    if (buf[0] || !t || !knowsAllTracks()) return buf;
    for (const TrackRow& r : readRows())
        if (r.track == t) return r.name;
    return {};
}

bool isThere(CuTrack t)
{
    CuTrackInfo info{ sizeof info };
    if (!knowsAllTracks()) return trackInfo(t, info);
    return H->trackInfo(t, &info) || A->partList(t, nullptr, 0) != CU_ARR_GONE;         // much less work than all rows
}

TrackNames readTrackNames()
{
    TrackNames all;
    const std::vector<TrackRow> rows = readRows();
    for (const TrackRow& r : rows) all.rows.push_back({ idOf(r.track), r.name, r.number, r.parent < 0 ? 0 : idOf(rows[(size_t)r.parent].track), kindOf(r), r.upper });
    return all;
}

Track describe(const std::vector<TrackRow>& all, size_t row)
{
    const TrackRow& r = all[row];
    Track out;
    out.id = g_trackIds.idFor(idOf(r.track));
    out.name = r.name;
    out.type = kindOf(r);
    out.position = (int)row + 1;
    out.enabled = (r.info.flags & CU_TRACK_ENABLED) != 0;
    out.number = r.number;
    if (r.parent >= 0) out.folder = g_trackIds.idFor(idOf(all[(size_t)r.parent].track));
    out.hidden = r.hidden;
    out.inClosedFolder = r.inClosedFolder;
    out.isFolder = r.info.type == CU_TRACK_FOLDER;
    out.closed = r.closed;
    out.holds = r.holds;
    out.upper = r.upper;
    for (size_t i = row + 1; r.stack && i < all.size(); ++i)
        if (all[i].parent == (int)row && all[i].layer) out.plays.push_back({ g_trackIds.idFor(idOf(all[i].track)), all[i].name, !all[i].layerOff });
    return out;
}

Plugin describePlugin(uint64_t device)
{
    Plugin p;
    p.id = g_pluginIds.idFor(device);
    p.name = plugins::name(device);
    return p;
}

TrackPlugins readPlugins(CuTrack t, const CuTrackInfo& info)
{
    TrackPlugins out;
    if (CuDeviceId instrument = plugins::instrumentOf(t)) out.instrument = describePlugin(instrument);
    if (!(info.flags & CU_TRACK_HAS_INSERTS)) return out;

    const bool watch = t != H->activeTrack();
    if (watch && H->trackWatch(t, 1) < 0) {
        out.read = false;
        return out;
    }
    const int slots = H->insertCount(t);
    for (int i = 0; i < slots; ++i) {
        CuInsert ins = H->insertAt(t, i);
        if (!ins) continue;
        char name[512]{};
        H->insertName(ins, name, sizeof name);
        Plugin p;
        p.id = g_pluginIds.idFor(plugins::ofInsert(ins));
        p.name = name;
        p.slot = i + 1;
        p.active = H->insertActive(ins) != 0;
        p.bypassed = H->insertBypassed(ins) != 0;
        out.inserts.push_back(std::move(p));
    }
    if (watch) H->trackWatch(t, 0);
    return out;
}

} // namespace cunductor::host
