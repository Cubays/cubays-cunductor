#include "cunductor/pointing.h"

#include <cubays/service_audio.h>
#include <cubays/service_view.h>

#include <algorithm>

#include "cunductor/song_part.h"
#include "cunductor/transport.h"
#include "internal.h"
#include "part_numbers.h"
#include "tracks.h"

namespace cunductor::host {
namespace {

constexpr int kMostAudio = 32;

const CuViewApi* g_view = nullptr;
const CuAudioApi* g_audio = nullptr;

uint64_t number(CuTrack t) { return (uint64_t)(uintptr_t)t; }

void add(Pointed& to, const Stretch& at)
{
    if (to.count++) to.at.take(at);
    else to.at = at;
}

void readLocators(Pointing& p)
{
    const std::optional<Transport> t = readTransport();
    if (!t) { p.complete = false; return; }
    p.cursor = t->ppq;
    p.locators = Stretch{ std::min(t->left, t->right), std::max(t->left, t->right) };
    p.cycle = t->cycle;
}

void readRange(Pointing& p)
{
    CuViewRange r{ sizeof r };
    int count = 0;
    std::vector<CuTrack> tracks(64);
    int status = g_view && CU_SVC_HAS_FN(CuViewApi, g_view, selectedRange) ? g_view->selectedRange(&r, tracks.data(), (int)tracks.size(), &count) : CU_VIEW_UNKNOWN;
    if (status == CU_VIEW_OK && count > (int)tracks.size()) {
        tracks.resize((size_t)count);
        status = g_view->selectedRange(&r, tracks.data(), count, &count);
    }
    if (status == CU_VIEW_OK) {
        p.range = Stretch{ r.startPpq, r.endPpq };
        tracks.resize((size_t)std::clamp(count, 0, (int)tracks.size()));
        for (CuTrack t : tracks) p.rangeTracks.push_back(number(t));
    } else if (status != CU_VIEW_NONE) {
        p.complete = false;
    }
}

void readEditor(Pointing& p)
{
    CuViewRange r{ sizeof r };
    int count = 0;
    std::vector<CuArrPartId> parts(16);
    const bool can = g_view && CU_SVC_HAS_FN(CuViewApi, g_view, editorRange);
    int status = can ? g_view->editorRange(&r, parts.data(), (int)parts.size(), &count) : CU_VIEW_UNKNOWN;
    if (can && count > (int)parts.size()) {
        parts.resize((size_t)count);
        status = g_view->editorRange(&r, parts.data(), count, &count);
    }
    if (status == CU_VIEW_OK) p.editorRange = Stretch{ r.startPpq, r.endPpq };
    else if (status != CU_VIEW_NONE) { p.complete = false; return; }
    parts.resize((size_t)std::clamp(count, 0, (int)parts.size()));
    for (const CuArrPartId part : parts) p.editedParts.push_back(knownPart(part));
    for (uint64_t part : p.editedParts) {
        const int before = p.notes.count;
        for (const Note& n : notesOf(part))
            if (n.selected) add(p.notes, { n.start, n.start + n.length });
        if (p.notes.count > before) p.notesIn.push_back({ part, p.notes.count - before });
    }
}

void add(Pointing& p, const CuAudioEvent& e)
{
    const Stretch at{ e.startPpq, e.endPpq };
    add(p.audio, at);
    if (p.audioList.size() < kMostAudio) p.audioList.push_back({ number(e.track), e.nameUtf8, at });
}

void readAudio(Pointing& p)
{
    const bool can = g_audio && CU_SVC_HAS_FN(CuAudioApi, g_audio, selectedList) && CU_SVC_HAS_FN(CuAudioApi, g_audio, eventInfo) && CU_SVC_HAS_FN(CuAudioApi, g_audio, eventList);
    std::vector<CuAudioEventId> ids(kMostAudio);
    const int n = can ? g_audio->selectedList(ids.data(), (int)ids.size()) : -1;
    if (n < 0) { p.complete = false; return; }
    if (n <= (int)ids.size()) {
        ids.resize((size_t)n);
        for (const CuAudioEventId id : ids) {
            CuAudioEvent e{ sizeof e };
            if (g_audio->eventInfo(id, &e) == CU_ARR_OK) add(p, e);
            else p.complete = false;
        }
        return;
    }
    // Each eventInfo looks for its event on the track: with many of them the whole track at once is much less work.
    for (const TrackRow& t : readRows()) {
        if (t.info.type != CU_TRACK_AUDIO) continue;
        std::vector<CuAudioEvent> all((size_t)std::max(0, g_audio->eventList(t.track, 0, nullptr, 0)));
        if (all.empty()) continue;
        all[0].structSize = sizeof all[0];
        const int there = g_audio->eventList(t.track, 0, all.data(), (int)all.size());
        if (there < 0) { p.complete = false; continue; }
        all.resize((size_t)std::min(there, (int)all.size()));
        for (const CuAudioEvent& e : all)
            if (e.flags & CU_AUDIO_SELECTED) add(p, e);
    }
}

} // namespace

void startPointing(const CuHost* h)
{
    g_view = cuGetViewApi(h);
    g_audio = cuGetAudioApi(h);
}

void Stretch::take(const Stretch& other)
{
    start = std::min(start, other.start);
    end = std::max(end, other.end);
}

Pointing readPointing()
{
    Pointing p;
    readLocators(p);
    readRange(p);
    readEditor(p);
    readAudio(p);
    for (uint64_t id : selectedParts())
        if (const auto part = readPart(id)) add(p.parts, { part->start, part->end });
    return p;
}

} // namespace cunductor::host
