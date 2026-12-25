// "song": the tempo, time signatures, markers, chords and arranger sections, in the form the steps take them.
//   args {"from_bar":1,"to_bar":32}; without them all of the song. The arranger is always told whole.
#include "song.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "cunductor/arranger.h"
#include "cunductor/chords.h"
#include "cunductor/host.h"
#include "cunductor/markers.h"
#include "cunductor/signatures.h"
#include "cunductor/song_track.h"
#include "cunductor/tempo.h"
#include "cunductor/track_names.h"
#include "curve_values.h"
#include "list.h"
#include "steps/song_plan.h"

namespace cunductor::requests {
namespace {

constexpr size_t kInShort = 16, kMost = 500;            // of one list

struct Within {
    double from = 0, to = std::numeric_limits<double>::max();
    size_t most = kMost;

    bool has(double at) const { return at > from - host::kSamePlace && at < to - host::kSamePlace; }
};

// all: what is there and lies `within`, each as one entry.
template <class T, class At, class Entry>
void listOnto(Json& out, const char* key, const std::vector<T>& all, const Within& within, At at, Entry entry)
{
    Json list = Json::array();
    size_t more = 0;
    for (size_t i = 0; i < all.size(); ++i) {
        if (!within.has(at(all[i]))) continue;
        if (list.items().size() < within.most) list.push(entry(i));
        else ++more;
    }
    if (list.items().empty()) return;
    out.set(key, std::move(list));
    if (more) out.set(std::string("more_") + key, (int64_t)more);
}

Json bpmJson(double bpm) { return std::round(bpm * 1000) / 1000; }
std::string signatureText(int beats, int unit) { return std::to_string(beats) + '/' + std::to_string(unit); }

// What holds where the reading begins, and where the song has several of them, each with its place.
void timeOnto(Json& out, const host::Tempo& t, const plan::Signatures& signatures, const Within& within, host::Bars& bars)
{
    const plan::Points points = t.on ? t.points : plan::Points{ { 0, t.fixed } };
    out.set("tempo", bpmJson(plan::bpmAt(points, within.from)));
    if (points.size() > 1)
        listOnto(out, "tempo_changes", points, within, [](const auto& p) { return p.at; }, [&](size_t i) {
            Json p = placeOf(points[i].at, bars).push(bpmJson(points[i].bpm));
            return i + 1 < points.size() && points[i + 1].ramp ? p.push("ramp") : p;
        });
    if (signatures.empty()) return;
    const std::optional<host::Bar> first = bars.around(within.from);
    const host::Signature& holds = plan::signatureAt(signatures, first ? first->number : signatures[0].bar);
    out.set("time_signature", signatureText(holds.beats, holds.unit));
    if (signatures.size() > 1)
        listOnto(out, "time_signature_changes", signatures, within, [](const auto& s) { return s.at; }, [&](size_t i) { return Json::array().push(signatures[i].bar).push(signatureText(signatures[i].beats, signatures[i].unit)); });
}

const char* wordFor(host::Follow how)
{
    switch (how) {
    case host::Follow::Off: break;
    case host::Follow::Chords: return "chords";
    case host::Follow::Scales: return "scales";
    case host::Follow::Root: return "root";
    case host::Follow::ChordsAndScales: return "chords_and_scales";
    case host::Follow::Voicings: return "voicings";
    case host::Follow::SingleVoice: return "single_voice";
    }
    return "off";
}

Json arrangerResult(host::Bars& bars)
{
    const std::vector<host::Section> sections = host::readSections();
    const std::vector<host::Chain> chains = host::readChains();
    if (sections.empty() && std::all_of(chains.begin(), chains.end(), [](const host::Chain& c) { return c.plays.empty(); })) return {};
    Json all = Json::array(), chained = Json::array();
    for (size_t i = 0; i < sections.size(); ++i)
        all.push(Json::object().set("section", (int64_t)i + 1).set("name", sections[i].name).set("from", placeOf(sections[i].start, bars)).set("to", placeOf(sections[i].end, bars)));
    for (const host::Chain& c : chains) {
        Json plays = Json::array();
        for (int p : c.plays) plays.push(p + 1);
        Json j = Json::object().set("name", c.name);
        if (c.active) j.set("active", true);
        chained.push(j.set("plays", std::move(plays)));
    }
    return Json::object().set("on", host::arrangerOn()).set("sections", std::move(all)).set("chains", std::move(chained));
}

Reply read(const Json& args)
{
    const auto no = [](const char* reason, std::string why) { return Reply::good(Json::object().set("cannot_read", reason).set("why", std::move(why))); };
    const std::optional<host::Song> song = host::readSong();
    const std::optional<host::Tempo> tempo = host::readTempo();
    if (!song && host::arrangeMissing().empty()) return no("unavailable", "No project is open in this Cubase.");
    if (!song || !tempo) return no("unavailable", "The song cannot be read here: " + (song ? host::globalMissing().empty() ? std::string("Cubase does not say its tempo") : host::globalMissing() : host::arrangeMissing()) + '.');
    host::Bars bars;
    Within within;
    const int64_t first = args["from_bar"].intOr(song->firstBar), last = args["to_bar"].intOr(song->lastBar);
    if (first > last || first > song->lastBar || last < song->firstBar)
        return no("out_of_range", "The project goes from bar " + std::to_string(song->firstBar) + " to bar " + std::to_string(song->lastBar) + '.');
    if (first > song->firstBar)
        if (const auto b = bars.number((int)first)) within.from = b->start;
    if (last < song->lastBar)
        if (const auto b = bars.number((int)last)) within.to = b->start + b->length;

    Json out = Json::object().set("first_bar", song->firstBar).set("last_bar", song->lastBar);
    timeOnto(out, *tempo, host::readSignatures(), within, bars);

    const std::vector<host::Marker> markers = host::readMarkers();
    listOnto(out, "markers", markers, { 0, within.to }, [&](const host::Marker& m) { return m.cycle ? m.end > within.from + host::kSamePlace ? std::max(m.start, within.from) : -1 : within.has(m.start) ? m.start : -1; }, [&](size_t i) {
        const host::Marker& m = markers[i];
        Json j = Json::object().set("marker", m.number);
        if (m.cycle) j.set("cycle", true);
        if (!m.name.empty()) j.set("name", m.name);
        j.set("from", placeOf(m.start, bars));
        return m.cycle ? j.set("to", placeOf(m.end, bars)) : j;
    });

    const std::vector<host::Chord> chords = host::readChords().value_or(std::vector<host::Chord>());
    // The one that is held where the reading begins belongs to it.
    Within heard = within;
    for (const host::Chord& c : chords)
        if (c.at < within.from + host::kSamePlace) heard.from = c.at;
    listOnto(out, "chords", chords, heard, [](const host::Chord& c) { return c.at; }, [&](size_t i) { return placeOf(chords[i].at, bars).push(chords[i].name); });
    if (host::anyFollows()) {
        Json follow = Json::array();
        for (const host::TrackNames::Row& r : host::readTrackNames().rows)
            if (const host::Follow how = host::followOf(r.track); how != host::Follow::Off) follow.push(Json::object().set("track", host::trackId(r.track)).set("name", r.name).set("follows", wordFor(how)));
        out.set("follow_chords", std::move(follow));
    }
    if (Json arranger = arrangerResult(bars); !arranger.isNull()) out.set("arranger", std::move(arranger));
    return Reply::good(std::move(out));
}

} // namespace

Json timeResult(const host::Song& song)
{
    Json out = Json::object();
    host::Bars bars;
    if (const std::optional<host::Tempo> tempo = host::readTempo()) timeOnto(out, *tempo, host::readSignatures(), { .most = kInShort }, bars);
    else out.set("tempo", bpmJson(song.bpm)).set("time_signature", signatureText(song.beats, song.unit));
    out.set("first_bar", song.firstBar).set("last_bar", song.lastBar);
    if (const auto chords = host::readChords(); chords && !chords->empty()) out.set("chords", (int64_t)chords->size());
    if (const auto sections = host::readSections(); !sections.empty()) out.set("arranger_sections", (int64_t)sections.size());
    return out;
}

Work song(const Request& r) { return inOneTurn(read(r.args)); }

} // namespace cunductor::requests
