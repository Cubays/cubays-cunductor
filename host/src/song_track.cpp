#include "cunductor/song_track.h"

#include <algorithm>

#include "cunductor/texts.h"
#include "arrange_api.h"
#include "cunductor/track_names.h"
#include "internal.h"
#include "tracks.h"

namespace cunductor::host {
namespace {

CuTrack handle(uint64_t track) { return (CuTrack)(uintptr_t)track; }

uint32_t typeOf(NewTrack t)
{
    switch (t) {
    case NewTrack::Instrument: return CU_TRACK_INSTRUMENT;
    case NewTrack::Midi: return CU_TRACK_MIDI;
    case NewTrack::Audio: return CU_TRACK_AUDIO;
    case NewTrack::Sampler: return CU_TRACK_SAMPLER;
    case NewTrack::Group: return CU_TRACK_GROUP;
    case NewTrack::Fx: return CU_TRACK_FX;
    case NewTrack::Vca: return CU_TRACK_VCA;
    case NewTrack::Folder: break;
    }
    return CU_TRACK_FOLDER;
}

} // namespace

Found findTrack(std::string_view id, uint64_t& track)
{
    track = g_trackIds.find(id);
    if (!track) return g_trackIds.isOld(id) ? Found::OldId : Found::UnknownId;
    return isThere(handle(track)) ? Found::Yes : Found::Gone;
}

std::string trackId(uint64_t track) { return g_trackIds.idFor(track); }

std::optional<Track> readTrack(uint64_t track)
{
    const std::vector<TrackRow> all = track ? readRows() : std::vector<TrackRow>();
    const auto at = std::find_if(all.begin(), all.end(), [&](const TrackRow& r) { return r.track == handle(track); });
    return at == all.end() ? std::nullopt : std::optional(describe(all, (size_t)(at - all.begin())));
}

TrackPlugins pluginsOf(uint64_t track)
{
    CuTrackInfo info;
    if (!trackInfo(handle(track), info)) return { false, {}, {} };
    return readPlugins(handle(track), info);
}

std::string placesMissing() { return A && CU_SVC_HAS_FN(CuArrangeApi, A, trackPlace) ? std::string() : kOlderCore; }

Outcome createTrack(NewTrack type, const std::string& name, uint64_t& track, const NewTrackAt& at, uint64_t* madeFolder)
{
    track = 0;
    if (madeFolder) *madeFolder = 0;
    CuArrTrackNew spec{ sizeof spec, typeOf(type), name.c_str(), handle(at.above) };
    if (!at.above) spec.folder = handle(at.folder);
    spec.channels = (uint32_t)at.channels;
    if ((at.above || at.folder || at.top || (type != NewTrack::Midi && type != NewTrack::Instrument)) && !placesMissing().empty()) return { false, placesMissing() };
    const std::vector<TrackNames::Row> before = readTrackNames().rows;
    if (at.top && !at.above && !at.folder)              // right below the last one in no folder: without a place Cubase would make the folder for its kind
        for (const TrackNames::Row& r : before)
            if (!r.folder) spec.after = handle(r.track);
    CuTrack made = nullptr;
    const Outcome o = outcome(A->trackCreate(H, &spec, &made));
    if (!o.ok) return o;
    track = (uint64_t)(uintptr_t)made;
    if (madeFolder && !spec.before && !spec.after && !spec.folder)
        for (const TrackNames::Row& r : readTrackNames().rows)
            if (r.track == track && std::none_of(before.begin(), before.end(), [&](const TrackNames::Row& b) { return b.track == r.folder; })) *madeFolder = r.folder;
    return o;
}

Outcome renameTrack(uint64_t track, const std::string& name) { return outcome(A->trackRename(H, handle(track), name.c_str())); }

Outcome moveTrack(uint64_t track, uint64_t above)
{
    if (!CU_SVC_HAS_FN(CuArrangeApi, A, trackMove)) return { false, kOlderCore };
    const int status = A->trackMove(H, handle(track), handle(above));
    if (status == CU_ARR_WRONG_KIND) return { false, say("the two tracks are not in the same folder of the track list") };
    return outcome(status);
}

Outcome placeTrack(uint64_t track, uint64_t folder, uint64_t above)
{
    if (const std::string why = placesMissing(); !why.empty()) return { false, why };
    const CuArrTrackPlace place{ sizeof place, 0, handle(above), nullptr, above ? nullptr : handle(folder) };
    const int status = A->trackPlace(H, handle(track), &place);
    if (status == CU_ARR_WRONG_KIND) return { false, say("Cubase does not let the track go to this place") };
    return outcome(status);
}

Outcome deleteTrack(uint64_t track) { return takenAway(A->trackDelete(H, handle(track))); }

} // namespace cunductor::host
