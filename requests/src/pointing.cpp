#include "pointing.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

#include "cunductor/host.h"
#include "cunductor/song_part.h"
#include "cunductor/song_track.h"

namespace cunductor::requests {
namespace {

Json place(double at, host::Bars& bars)
{
    const auto bar = bars.around(at);
    return bar ? Json::array().push(bar->number).push(std::round(std::max(1.0, bar->beatAt(at)) * 1e4) / 1e4) : Json();
}

Json stretch(const host::Stretch& s, host::Bars& bars) { return Json::object().set("from", place(s.start, bars)).set("to", place(s.end, bars)); }

bool around(const host::Stretch& a, const host::Stretch& b) { return a.start <= b.start + host::kSamePlace && b.end <= a.end + host::kSamePlace; }

struct Hint {
    const char* by;
    host::Stretch at;
};

std::vector<Hint> hints(const host::Pointing& p)
{
    std::vector<Hint> all;
    if (p.range) all.push_back({ "range", *p.range });
    if (p.editorRange) all.push_back({ "editor_range", *p.editorRange });
    if (p.notes.count) all.push_back({ "notes", p.notes.at });
    if (p.parts.count || p.audio.count) {
        host::Stretch at = p.parts.count ? p.parts.at : p.audio.at;
        if (p.audio.count) at.take(p.audio.at);
        all.push_back({ "selection", at });
    }
    if (p.cycle && p.locators && !p.locators->empty()) all.push_back({ "cycle", *p.locators });
    return all;
}

Json counted(const host::Pointed& p, host::Bars& bars)
{
    const Json at = stretch(p.at, bars);
    return Json::object().set("count", p.count).set("from", at["from"]).set("to", at["to"]);
}

Json markerResult(const host::Marker& m, std::optional<double> end, host::Bars& bars)
{
    Json j = Json::object();
    if (!m.name.empty()) j.set("name", m.name);
    j.set("number", m.number).set("from", place(m.start, bars));
    if (end) j.set("to", place(*end, bars));
    if (m.cycle) j.set("cycle", true);
    return j;
}

} // namespace

Json pointingResult(const host::Pointing& p, const std::vector<host::Marker>& markers, host::Bars& bars)
{
    Json out = Json::object();
    if (const std::vector<Hint> all = hints(p); !all.empty()) {
        Json here = stretch(all[0].at, bars).set("by", all[0].by), others = Json::array();
        for (size_t i = 1; i < all.size(); ++i)
            if (!around(all[0].at, all[i].at) && !around(all[i].at, all[0].at)) others.push(all[i].by);
        if (!others.items().empty()) here.set("disagrees", std::move(others));
        out.set("here", std::move(here));
    }
    if (p.range) {
        Json range = stretch(*p.range, bars), tracks = Json::array();
        for (uint64_t t : p.rangeTracks) tracks.push(host::trackId(t));
        out.set("range", std::move(range.set("tracks", std::move(tracks))));
    }
    if (p.editorRange) {
        Json range = stretch(*p.editorRange, bars), parts = Json::array();
        for (uint64_t part : p.editedParts) parts.push(host::partId(part));
        out.set("editor_range", std::move(range.set("parts", std::move(parts))));
    }
    if (p.notes.count) {
        Json notes = counted(p.notes, bars), parts = Json::array();
        for (const host::NotesIn& in : p.notesIn) parts.push(Json::object().set("part", host::partId(in.part)).set("count", in.count));
        out.set("notes", std::move(notes.set("parts", std::move(parts))));
    }
    if (p.parts.count) out.set("parts", counted(p.parts, bars));
    if (p.audio.count) {
        Json audio = counted(p.audio, bars), list = Json::array();
        for (const host::PointedAudio& a : p.audioList) list.push(stretch(a.at, bars).set("track", host::trackId(a.track)).set("name", a.name));
        out.set("audio", std::move(audio.set("list", std::move(list))));
    }
    Json marked = Json::array();
    for (const host::Marker& m : markers)
        if (m.selected) marked.push(markerResult(m, m.cycle ? std::optional(m.end) : std::nullopt, bars));
    if (!marked.items().empty()) out.set("markers", std::move(marked));
    if (p.locators) out.set("locators", stretch(*p.locators, bars).set("cycle", p.cycle));
    if (p.cursor) out.set("cursor", place(*p.cursor, bars));
    if (!p.complete) out.set("incomplete", true);
    return out;
}

Json sectionsResult(const std::vector<host::Marker>& markers, host::Bars& bars)
{
    Json out = Json::array();
    for (size_t i = 0; i < markers.size(); ++i) {
        std::optional<double> end;
        if (markers[i].cycle) end = markers[i].end;
        else if (const auto next = std::find_if(markers.begin() + (ptrdiff_t)i + 1, markers.end(), [](const host::Marker& m) { return !m.cycle; }); next != markers.end()) end = next->start;
        out.push(markerResult(markers[i], end, bars));
    }
    return out;
}

} // namespace cunductor::requests
