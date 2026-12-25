#include <cubays/service_view.h>

#include "fake_state.h"

namespace cunductor::host {
namespace {

// What every call meets. True = it goes on and answers F->viewAnswer.
bool does() { return F->viewAnswer >= 0; }

FakeCubase::Track* trackOfPart(uint64_t part)
{
    for (auto& t : F->tracks)
        if (t.parts.count(part)) return &t;
    return nullptr;
}
void choose(uint64_t part)
{
    for (auto& t : F->tracks)
        for (auto& [id, p] : t.parts) p.selected = id == part;
}

int selectTracks(const CuHost*, const CuTrack* tracks, int count)
{
    for (int i = 0; i < count; ++i)
        if (!F->track(of(tracks[i]))) return CU_VIEW_GONE;
    if (!does()) return F->viewAnswer;
    F->chosenTracks.clear();
    for (int i = 0; i < count; ++i) F->chosenTracks.push_back(of(tracks[i]));
    return F->viewAnswer;
}
int selectTracksAsClicked(const CuHost* self, const CuTrack* tracks, int count)
{
    const int answer = selectTracks(self, tracks, count);
    if (answer >= 0) F->armedTracks = F->chosenTracks;
    return answer;
}
int scrollTo(const CuHost*, double from)
{
    if (from < 0) return CU_VIEW_OUT_OF_RANGE;
    if (does()) F->scrolledAlong = from;
    return F->viewAnswer;
}
int showTrack(const CuHost*, CuTrack track)
{
    if (!F->track(of(track))) return CU_VIEW_GONE;
    if (does()) F->scrolledTo = of(track);
    return F->viewAnswer;
}
int selectParts(const CuHost*, const CuArrPartId* parts, int count)
{
    const auto* track = count == 1 ? trackOfPart(parts[0]) : nullptr;
    if (!track) return CU_VIEW_GONE;
    if (!does()) return F->viewAnswer;
    choose(parts[0]);
    F->scrolledTo = track->handle;
    return F->viewAnswer;
}
int selectNotes(const CuHost*, CuArrPartId part, const CuArrNoteId* notes, int count)
{
    if (!trackOfPart(part)) return CU_VIEW_GONE;
    if (!does()) return F->viewAnswer;
    for (auto& t : F->tracks)
        for (auto& [id, p] : t.parts)
            for (auto& [note, n] : p.notes) n.selected = id == part && std::find(notes, notes + count, note) != notes + count;
    return F->viewAnswer;
}
int showEditor(const CuHost*, CuArrPartId part)
{
    if (!trackOfPart(part)) return CU_VIEW_GONE;
    if (F->viewAnswer == CU_VIEW_KEEPS) return choose(part), CU_VIEW_KEEPS;
    if (!does()) return F->viewAnswer;
    choose(part);
    F->editorPart = part;
    return F->viewAnswer;
}
int visibleRange(CuViewRange* out)
{
    if (!out || out->structSize < sizeof *out) return CU_VIEW_BAD_ARG;
    *out = { sizeof *out, 0, F->visible.first, F->visible.second };
    return CU_VIEW_OK;
}
int showRange(const CuHost*, double from, double to)
{
    if (to <= from) return CU_VIEW_OUT_OF_RANGE;
    if (does()) F->zoomedTo = { from, to };
    return F->viewAnswer;
}

} // namespace

const int FakeCubase::kViewNotSeen = CU_VIEW_NOT_SEEN, FakeCubase::kViewKeeps = CU_VIEW_KEEPS, FakeCubase::kViewBusy = CU_VIEW_BUSY,
          FakeCubase::kViewTyping = CU_VIEW_TYPING, FakeCubase::kViewUnknown = CU_VIEW_UNKNOWN;

void fakeView(CuViewApi& v)
{
    v = { CU_VIEW_API_VERSION, sizeof v };
    v.selectTracks = selectTracks;
    v.selectParts = selectParts;
    v.selectNotes = selectNotes;
    v.showTrack = showTrack;
    v.showRange = showRange;
    v.visibleRange = visibleRange;
    v.showEditor = showEditor;
    v.selectTracksAsClicked = selectTracksAsClicked;
    v.scrollTo = scrollTo;
}

} // namespace cunductor::host
