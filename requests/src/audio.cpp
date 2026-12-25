// "audio": the audio events of a track, or one of them; an audio part comes with the events in it.
//   args {"track":"t-.."} or {"event":"a-.."}, and {"from_bar":1,"to_bar":8,"first":1,"max":200}
// What is as Cubase makes a new event is left out: no volume means 0 dB.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>

#include "cunductor/audio_event.h"
#include "cunductor/host.h"
#include "cunductor/song_part.h"
#include "cunductor/song_track.h"
#include "cunductor/tempo.h"
#include "cunductor/track_version.h"
#include "curve_values.h"
#include "list.h"
#include "messages_of.h"
#include "processes.h"

namespace cunductor::requests {
namespace {

constexpr auto kSlice = std::chrono::milliseconds(8);      // of one UI turn

double rounded(double v, double by) { return std::round(v * by) / by; }

struct Reader {
    std::string track, event;
    int64_t fromBar = INT64_MIN, toBar = INT64_MAX, first = 1, max = 200;

    host::Bars bars;
    uint64_t song = 0, handle = 0;
    double from = 0, to = 0;
    std::vector<host::AudioEvent> list;
    size_t next = 0;
    int64_t total = 0;
    Json events = Json::array(), files = Json::array();
    std::map<std::string, int64_t> fileNumbers;

    static Reply no(const char* reason, std::string why) { return Reply::good(Json::object().set("cannot_read", reason).set("why", std::move(why))); }
    static Reply notFound(host::Found f) { return Reply::refused(f == host::Found::OldId ? code::oldId : f == host::Found::UnknownId ? code::unknownId : code::gone); }

    std::optional<Reply> begin()
    {
        const std::optional<host::Song> s = host::readSong();
        if (const std::string why = host::audioMissing(); !why.empty() || !s) return no("unavailable", "Audio events cannot be read in this Cubase: " + why + '.');
        song = s->id;
        if (!event.empty()) {
            uint64_t id = 0;
            if (const host::Found f = host::findEvent(event, id); f != host::Found::Yes) return notFound(f);
            const auto e = host::readEvent(id);
            if (!e) return Reply::refused(code::gone);
            handle = e->track;
            list = { *e };
        } else {
            if (const host::Found f = host::findTrack(track, handle); f != host::Found::Yes) return notFound(f);
            const std::optional<host::Track> t = host::readTrack(handle);
            if (!t || std::string(t->type) != "audio") return no("wrong_kind", "This is no audio track. Audio events are only on audio tracks; cunductor_notes reads the MIDI parts of the others.");
            list = host::eventsOf(handle);
        }
        const auto a = bars.number((int)std::clamp<int64_t>(fromBar, s->firstBar, s->lastBar)), b = bars.number((int)std::clamp<int64_t>(toBar, s->firstBar, s->lastBar));
        if (!a || !b || fromBar > s->lastBar || toBar < s->firstBar || fromBar > toBar)
            return no("out_of_range", "The project goes from bar " + std::to_string(s->firstBar) + " to bar " + std::to_string(s->lastBar) + '.');
        from = a->start;
        to = toBar >= s->lastBar ? std::max(s->length, b->start + b->length) : b->start + b->length;
        return std::nullopt;
    }

    Json place(double at)
    {
        const auto bar = bars.around(at);
        return bar ? Json::array().push(bar->number).push(rounded(std::max(1.0, bar->beatAt(at)), 1e3)) : Json();
    }
    // A time as beats, as the steps take it.
    Json beats(double fromSeconds, double seconds, double at)
    {
        const auto bar = bars.around(at);
        const std::optional<double> a = host::placeAt(fromSeconds), b = host::placeAt(fromSeconds + seconds);
        return bar && a && b ? Json(rounded((*b - *a) * bar->unit / 4, 1e3)) : Json();
    }
    int64_t fileOf(uint64_t id)
    {
        const std::optional<host::AudioClip> c = host::clipOf(id);
        if (!c) return 0;
        const auto [known, isNew] = fileNumbers.emplace(c->file + '\n' + c->name, (int64_t)files.items().size() + 1);
        if (isNew) {
            Json j = Json::object().set("file", c->file.empty() ? Json(c->name) : Json(c->file)).set("seconds", rounded(c->seconds, 1e3));
            if (c->bpm > 0) j.set("bpm", rounded(c->bpm, 1e2));
            if (c->musical) j.set("musical_mode", true);
            if (c->unit) j.set("signature", std::to_string(c->beatsInBar) + '/' + std::to_string(c->unit)).set("bars", c->bars).set("beats", c->beats);
            files.push(std::move(j));
        }
        return known->second;
    }

    // Of a fade that is no straight line.
    void shape(Json& j, const host::AudioEvent& e, bool in)
    {
        using Way = host::FadeShape::Way;
        const std::optional<host::FadeShape> s = (in ? e.fadeIn : e.fadeOut) >= 1e-3 ? host::fadeShapeOf(e.id, in) : std::nullopt;
        if (!s || (s->points.size() == 2 && s->way != Way::Other && s->points[0].second == (in ? 0 : 1) && s->points[1].second == (in ? 1 : 0))) return;
        Json points = Json::array();
        for (const auto& [x, y] : s->points) points.push(Json::array().push(rounded(x, 1e3)).push(rounded(y, 1e3)));
        j.set(in ? "fade_in_shape" : "fade_out_shape", Json::object().set("way", s->way == Way::Lines ? "lines" : s->way == Way::Spline ? "spline" : s->way == Way::Damped ? "damped" : "other").set("points", std::move(points)));
    }

    Json read(const host::AudioEvent& e, bool inPart)
    {
        Json j = Json::object();
        if (!inPart) j.set("id", host::eventId(e.id));
        j.set("name", e.name).set("start", place(e.start)).set("end", place(e.end));
        if (e.selected) j.set("selected", true);
        if (e.muted) j.set("muted", true);
        if (e.locked) j.set("locked", true);
        if (e.isPart) {
            Json inside = Json::array();
            for (const host::AudioEvent& in : host::eventsIn(e.id)) inside.push(read(in, true));
            return std::move(j.set("audio_part", true).set("events", std::move(inside)));
        }
        if (const int64_t file = fileOf(e.id)) j.set("file", file);
        if (e.volume <= host::kSilence) j.set("volume", "-oo");
        else if (std::fabs(e.volume) >= 0.005) j.set("volume", rounded(e.volume, 1e2));
        if (e.volumeCurve) {
            const std::vector<host::CurvePoint> points = host::volumeCurveOf(e.id);
            Json curve = Json::object();
            describeCurve(curve, points, bars, [](double db) { return db <= -59.995 ? Json("-oo") : Json(rounded(db, 1e2)); }, true);
            j.set("volume_curve", points.empty() ? Json(true) : std::move(curve));
        }
        if (e.fadeIn >= 1e-3) j.set("fade_in", beats(e.startSeconds, e.fadeIn, e.start));
        if (e.fadeOut >= 1e-3) j.set("fade_out", beats(e.endSeconds - e.fadeOut, e.fadeOut, e.end - 2 * host::kSamePlace));
        shape(j, e, true), shape(j, e, false);
        if (e.crossedAfter && !inPart) j.set("crossfade_to", host::eventId(e.crossedAfter));
        if (std::fabs(e.pitch) >= 0.005) j.set("pitch", rounded(e.pitch, 1e2));
        if (std::fabs(e.stretch - 1) >= 1e-4) j.set("stretch", rounded(e.stretch, 1e4));
        if (const std::vector<host::SoundProcess> done = host::processesOf(e.id); !done.empty()) j.set("processes", processList(done));
        return j;
    }

    std::optional<Reply> turn()
    {
        if (!song) {
            if (auto r = begin()) return r;
        } else if (const auto s = host::readSong(); !s || s->id != song) {
            return Reply::refused(code::changing);
        }
        for (const auto start = std::chrono::steady_clock::now(); next < list.size(); ++next) {
            if (std::chrono::steady_clock::now() - start > kSlice) return std::nullopt;
            const std::optional<host::AudioEvent> e = host::readEvent(list[next].id);
            if (!e) return Reply::refused(code::changing);
            if (e->end <= from + host::kSamePlace || e->start >= to - host::kSamePlace) continue;
            if (++total >= first && (int64_t)events.items().size() < max) events.push(read(*e, false));
        }
        const std::optional<host::Track> t = host::readTrack(handle);
        const int64_t reached = first + (int64_t)events.items().size();
        Json out = Json::object().set("track", t ? toJson(messageOf(*t)) : Json()).set("total", total).set("next", reached <= total ? Json(reached) : Json());
        out.set("events", std::move(events)).set("files", std::move(files));
        if (const auto versions = host::versionsOf(handle); versions.size() > 1) {
            Json all = Json::array();
            for (const host::TrackVersion& v : versions) all.push(Json::object().set("version", (int64_t)all.items().size() + 1).set("name", v.name).set("active", v.active));
            out.set("versions", std::move(all));
        }
        return Reply::good(std::move(out));
    }
};

} // namespace

Work audio(const Request& r)
{
    Reader reader;
    reader.track = r.args["track"].str();
    reader.event = r.args["event"].str();
    if (reader.track.empty() == reader.event.empty()) return inOneTurn(Reply::refused(code::badRequest));
    reader.fromBar = r.args["from_bar"].intOr(reader.fromBar);
    reader.toBar = r.args["to_bar"].intOr(reader.toBar);
    reader.first = std::max<int64_t>(r.args["first"].intOr(1), 1);
    reader.max = std::clamp<int64_t>(r.args["max"].intOr(reader.max), 1, 1000);
    return [reader = std::move(reader), turns = 0]() mutable -> std::optional<Reply> {
        ++turns;
        auto reply = reader.turn();
        if (reply) host::log("audio: " + (reply->ok ? std::to_string(reader.total) + " event(s)" : reply->code) + " in " + std::to_string(turns) + " turn(s)");
        return reply;
    };
}

} // namespace cunductor::requests
