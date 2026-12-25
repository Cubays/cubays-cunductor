#include "cunductor/view.h"

#include <cubays/service_view.h>

#include <set>

#include "cunductor/audio_event.h"
#include "cunductor/marks.h"
#include "cunductor/song_part.h"
#include "cunductor/track_names.h"
#include "internal.h"
#include "part_numbers.h"

namespace cunductor::host {
namespace {

const CuViewApi* view() { return H ? cuGetViewApi(H) : nullptr; }
CuTrack trackOfHandle(uint64_t t) { return (CuTrack)(uintptr_t)t; }

Sight seen(int status)
{
    switch (status) {
    case CU_VIEW_OK: return Sight::Done;
    case CU_VIEW_NOT_SEEN: return Sight::NotSeen;
    case CU_VIEW_KEEPS: return Sight::Keeps;
    case CU_VIEW_BUSY: return Sight::Busy;
    case CU_VIEW_TYPING: return Sight::Typing;
    case CU_VIEW_GONE:
    case CU_VIEW_NO_PROJECT:
    case CU_VIEW_PROJECT_CHANGED: return Sight::Gone;
    default: return status > 0 ? Sight::Done : Sight::Failed;
    }
}

} // namespace

std::string viewMissing()
{
    const CuViewApi* v = view();
    return v && CU_SVC_HAS_FN(CuViewApi, v, selectTracks) && CU_SVC_HAS_FN(CuViewApi, v, selectParts) && CU_SVC_HAS_FN(CuViewApi, v, selectNotes) &&
                   CU_SVC_HAS_FN(CuViewApi, v, showTrack) && CU_SVC_HAS_FN(CuViewApi, v, showRange) && CU_SVC_HAS_FN(CuViewApi, v, showEditor)
        ? "" : "the Cubays core cannot select or scroll in this Cubase version";
}

Sight selectTrack(uint64_t track)
{
    if (!viewMissing().empty()) return Sight::Failed;
    const CuTrack t = trackOfHandle(track);
    const CuViewApi* v = view();
    const auto select = CU_SVC_HAS_FN(CuViewApi, v, selectTracksAsClicked) ? v->selectTracksAsClicked : v->selectTracks;
    const Sight selected = seen(select(H, &t, 1));
    return selected == Sight::Done || selected == Sight::NotSeen ? seen(view()->showTrack(H, t)) : selected;
}

Sight selectTracksOf(const Marked& all)
{
    if (!viewMissing().empty()) return Sight::Failed;
    std::set<uint64_t> on(all.tracks.begin(), all.tracks.end());
    for (const uint64_t p : all.parts)
        if (const auto part = readPart(p)) on.insert(part->track);
    for (const uint64_t e : all.events)
        if (const auto event = readEvent(e)) on.insert(event->track);
    std::vector<CuTrack> tracks;
    for (const TrackNames::Row& r : readTrackNames().rows)
        if (on.contains(r.track)) tracks.push_back(trackOfHandle(r.track));
    if (tracks.empty()) return Sight::Gone;
    const Sight selected = seen(view()->selectTracks(H, tracks.data(), (int)tracks.size()));
    if (selected != Sight::Done && selected != Sight::NotSeen) return selected;
    for (const CuTrack t : tracks)
        if (const Sight s = seen(view()->showTrack(H, t)); s != Sight::NotSeen) return s;
    return Sight::NotSeen;
}

Sight selectPart(uint64_t part)
{
    const CuArrPartId id = partNow(part);
    return viewMissing().empty() ? seen(view()->selectParts(H, &id, 1)) : Sight::Failed;
}

Sight selectNotes(uint64_t part, const std::vector<uint64_t>& notes)
{
    if (!viewMissing().empty()) return Sight::Failed;
    const CuArrPartId now = partNow(part);
    const NotesNow noteNow(now);
    std::vector<CuArrNoteId> ids;
    for (const uint64_t n : notes) ids.push_back(noteNow(n));
    return seen(view()->selectNotes(H, now, ids.data(), (int)ids.size()));
}

Sight openEditor(uint64_t part) { return viewMissing().empty() ? seen(view()->showEditor(H, partNow(part))) : Sight::Failed; }

Sight showSpan(double from, double to) { return viewMissing().empty() ? seen(view()->showRange(H, from, to)) : Sight::Failed; }

Sight scrollAlong(double from, double to)
{
    if (!viewMissing().empty()) return Sight::Failed;
    return CU_SVC_HAS_FN(CuViewApi, view(), scrollTo) ? seen(view()->scrollTo(H, from)) : showSpan(from, to);
}

std::optional<std::pair<double, double>> visibleSpan()
{
    CuViewRange r{ sizeof r };
    if (!viewMissing().empty() || !CU_SVC_HAS_FN(CuViewApi, view(), visibleRange) || view()->visibleRange(&r) != CU_VIEW_OK) return std::nullopt;
    return std::pair{ r.startPpq, r.endPpq };
}

} // namespace cunductor::host
