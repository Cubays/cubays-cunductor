// Places in the made-up Cubase's track list: next to a track, in a folder, and in the folder it keeps for new tracks of a kind.
#include <iterator>

#include "fake_state.h"

namespace cunductor::host {
namespace {

using Track = FakeCubase::Track;

bool liesIn(const Track& t, uint64_t folder)
{
    for (const Track* at = &t; at && at->folder; at = F->track(at->folder))
        if (at->folder == folder) return true;
    return false;
}

// `moving`: a track and, of a folder, all that is in it.
int put(std::vector<Track> moving, CuTrack before, CuTrack after, CuTrack folder)
{
    const Track* beside = F->track(of(before ? before : after ? after : folder));
    if ((before != nullptr) + (after != nullptr) + (folder != nullptr) > 1) return CU_ARR_BAD_ARG;
    if ((before || after || folder) && !beside) return CU_ARR_GONE;
    if (folder && beside->type != CU_TRACK_FOLDER) return CU_ARR_WRONG_KIND;
    moving[0].folder = folder ? of(folder) : beside ? beside->folder : 0;
    size_t at = beside ? (size_t)(beside - F->tracks.data()) : F->tracks.size();
    if (after || folder)
        for (++at; at < F->tracks.size() && liesIn(F->tracks[at], beside->handle);) ++at;
    F->tracks.insert(F->tracks.begin() + (ptrdiff_t)at, std::make_move_iterator(moving.begin()), std::make_move_iterator(moving.end()));
    return CU_ARR_OK;
}

// The group channel a track of `tracks` plays into for where it lies, or none.
const Destination* busOf(const std::vector<Track>& tracks, const Track& t)
{
    for (uint64_t in = t.folder; in;) {
        if (const auto bus = F->folderBus.find(in); bus != F->folderBus.end()) return &bus->second;
        const auto at = std::find_if(tracks.begin(), tracks.end(), [&](const Track& x) { return x.handle == in; });
        in = at == tracks.end() ? 0 : at->folder;
    }
    return nullptr;
}

} // namespace

void rerouteMoved(const std::vector<Track>& was, const std::vector<Track>& now)
{
    for (const Track& t : now) {
        const auto old = std::find_if(was.begin(), was.end(), [&](const Track& x) { return x.handle == t.handle; });
        if (old == was.end() || !t.channel) continue;
        const auto *from = busOf(was, *old), *to = busOf(now, t);
        if (from != to) F->channels[t.channel].output = to ? *to : FakeCubase::Channel{}.output;
    }
}

int insertNewTrack(Track track, const CuArrTrackNew& where)
{
    const char* own = track.type == CU_TRACK_GROUP ? "Group Tracks" : track.type == CU_TRACK_FX ? "FX Tracks" : track.type == CU_TRACK_VCA ? "VCA Tracks" : nullptr;
    CuTrack folder = where.folder;
    if (own && !where.before && !where.after && !folder) {
        if (!F->track(own)) F->tracks.push_back({ F->next++, CU_TRACK_FOLDER, own });
        folder = handle(F->track(own)->handle);
    }
    return put({ std::move(track) }, where.before, where.after, folder);
}

int placeTrackAt(uint64_t track, const CuArrTrackPlace& where)
{
    if (!F->track(track)) return CU_ARR_GONE;
    std::vector<Track> moving;
    for (const Track& t : F->tracks)
        if (t.handle == track || liesIn(t, track)) moving.push_back(t);
    for (CuTrack to : { where.before, where.after, where.folder })
        if (std::any_of(moving.begin(), moving.end(), [&](const Track& t) { return t.handle == of(to); })) return CU_ARR_BAD_ARG;
    const std::vector<Track> was = F->tracks;
    std::erase_if(F->tracks, [&](const Track& t) { return std::any_of(moving.begin(), moving.end(), [&](const Track& m) { return m.handle == t.handle; }); });
    const int status = put(std::move(moving), where.before, where.after, where.folder);
    if (status == CU_ARR_OK) rerouteMoved(was, F->tracks);
    return status;
}

} // namespace cunductor::host
