// "notes": the MIDI parts of a track, or one part, with their notes in the form notes.write takes.
//   args {"track":"t-.."} or {"part":"m-.."}, and {"from_bar":1,"to_bar":8,"first":1,"max":500}; max 0 = only the parts
// "selected":true lists only what he has selected, "outside":true the notes outside the part's borders instead of the others.
// Each part has its "controllers" in short; "controller":1 adds the points of that one. "expression":true adds how the notes are
// played, see expression_read.h; "slots":true with it what the expression map sends. A track also has its "patterns", see
// patterns_read.h.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>

#include "cunductor/audio_event.h"
#include "cunductor/host.h"
#include "cunductor/song_part.h"
#include "cunductor/song_track.h"
#include "cunductor/track_names.h"
#include "cunductor/track_version.h"
#include "cunductor/unseen.h"
#include "curve_read.h"
#include "expression_read.h"
#include "list.h"
#include "messages_of.h"
#include "patterns_read.h"
#include "shared_read.h"
#include "steps/names.h"
#include "steps/outside.h"

namespace cunductor::requests {
namespace {

constexpr auto kSlice = std::chrono::milliseconds(8);      // of one UI turn
constexpr int kMostParts = 200;                             // in one answer

double rounded(double v) { return std::round(v * 1e4) / 1e4; }

struct Reader {
    std::string track, part;
    int64_t fromBar = INT64_MIN, toBar = INT64_MAX, first = 1, max = 500;

    Json controller;                // whose points are wanted too
    bool onlySelected = false, onlyOutside = false;
    bool expression = false, slots = false;
    std::vector<host::Expression> offered;      // by the instrument of the track

    host::Bars bars;
    uint64_t song = 0, handle = 0;
    double from = 0, to = 0;
    std::vector<uint64_t> list;
    size_t next = 0;
    int64_t total = 0, listed = 0;
    int moreParts = 0;
    Json parts = Json::array();
    PatternsRead patterns;
    std::optional<host::SharedParts> shared;            // while the parts of all tracks are looked through, and then
    host::TrackNames names;
    bool looked = false;
    std::map<uint64_t, uint64_t> toldIn;                // of a shared copy: the part of this answer that says where the others are

    static Reply no(const char* reason, std::string why) { return Reply::good(Json::object().set("cannot_read", reason).set("why", std::move(why))); }
    static Reply notFound(host::Found f) { return Reply::refused(f == host::Found::OldId ? code::oldId : f == host::Found::UnknownId ? code::unknownId : code::gone); }

    std::optional<Reply> begin()
    {
        const std::optional<host::Song> s = host::readSong();
        if (!s) return no("unavailable", "Parts and notes cannot be read in this Cubase: " + host::arrangeMissing() + '.');
        song = s->id;
        if (!part.empty()) {
            uint64_t id = 0;
            if (const host::Found f = host::findPart(part, id); f != host::Found::Yes) return notFound(f);
            const auto p = host::readPart(id);
            if (!p) return Reply::refused(code::gone);
            handle = p->track;
            list = { id };
        } else {
            if (const host::Found f = host::findTrack(track, handle); f != host::Found::Yes) return notFound(f);
            if (host::holdsParts(handle) != host::Holds::Parts) return no("wrong_kind", host::eventsOf(handle).empty() ? "This kind of track has no MIDI parts." : "This is an audio track: cunductor_audio reads its audio events.");
            list = host::partsOf(handle);
        }
        if (expression) offered = host::expressionsOf(handle);
        const auto a = bars.number((int)std::clamp<int64_t>(fromBar, s->firstBar, s->lastBar)), b = bars.number((int)std::clamp<int64_t>(toBar, s->firstBar, s->lastBar));
        if (!a || !b || fromBar > s->lastBar || toBar < s->firstBar || fromBar > toBar)
            return no("out_of_range", "The project goes from bar " + std::to_string(s->firstBar) + " to bar " + std::to_string(s->lastBar) + '.');
        from = a->start;
        to = toBar >= s->lastBar ? std::max(s->length, b->start + b->length) : b->start + b->length;
        if (part.empty()) patterns = PatternsRead(handle, from, to, max && !onlySelected && !onlyOutside, bars);
        return std::nullopt;
    }

    Json place(double at)
    {
        const auto bar = bars.around(at);
        return bar ? Json::array().push(bar->number).push(rounded(std::max(1.0, bar->beatAt(at)))) : Json();
    }

    // false = it is not there any more
    bool read(uint64_t id)
    {
        const std::optional<host::Part> p = host::readPart(id);
        if (!p || p->track != handle) return false;
        if (p->end <= from + host::kSamePlace || p->start >= to - host::kSamePlace) return true;
        if ((int)parts.items().size() >= kMostParts) return ++moreParts, true;

        int count = 0, muted = 0, selected = 0, outside = 0, low = 127, high = 0, channel = -1;
        bool mixed = false;
        std::vector<host::Note> in;
        for (const host::Note& n : host::notesOf(id)) {
            const bool out = !inPart(n, p->start, p->end);
            outside += out;
            if (n.start < from - host::kSamePlace || n.start >= to - host::kSamePlace) continue;
            if (!out) {             // what is told of the part is what is heard of it
                ++count;
                muted += n.muted;
                selected += n.selected;
                low = std::min(low, n.pitch);
                high = std::max(high, n.pitch);
            }
            if (!out || onlyOutside) {
                mixed |= channel >= 0 && channel != n.channel;
                channel = n.channel;
            }
            if (out != onlyOutside || (onlySelected && !n.selected)) continue;
            if (++total >= first && listed < max) in.push_back(n), ++listed;
        }
        Json j = Json::object().set("id", host::partId(id)).set("name", p->name).set("start", place(p->start)).set("end", place(p->end)).set("notes", count);
        if (count) j.set("lowest", pitchName(low)).set("highest", pitchName(high));
        if (count && !mixed && channel) j.set("channel", channel + 1);
        if (const auto told = toldIn.find(id); told != toldIn.end()) {
            j.set("shared_like", host::partId(told->second));
        } else if (const std::vector<uint64_t> others = shared->of(id); !others.empty()) {
            j.set("shared_with", sharedResult(others, names));
            for (const uint64_t other : others) toldIn[other] = id;
        }
        if (p->selected) j.set("selected", true);
        if (p->muted) j.set("muted", true);
        if (p->locked) j.set("locked", true);
        if (muted) j.set("muted_notes", muted);
        if (selected) j.set("selected_notes", selected);
        if (outside) j.set("notes_outside", outside);
        if (!in.empty()) {
            Json out = Json::array();
            for (const host::Note& n : in) {
                const auto bar = bars.around(n.start);
                if (!bar) continue;
                Json note = Json::array().push(n.pitch).push(bar->number).push(rounded(std::max(1.0, bar->beatAt(n.start)))).push(rounded(n.length * bar->unit / 4)).push(n.velocity);
                if (mixed) note.push(n.channel + 1);
                if (n.selected) note.push("selected");
                out.push(std::move(note));
            }
            j.set("list", std::move(out));
        }
        if (Json c = controllersRead(id, onlyOutside ? from : std::max(from, p->start), onlyOutside ? to : std::min(to, p->end), controller, bars); !c.isNull()) j.set("controllers", std::move(c));
        if (expression) {
            if (Json r = rangesRead(id, bars); !r.isNull()) j.set("ranges", std::move(r));
            if (Json r = playedRead(id, in, offered, bars); !r.isNull()) j.set("played", std::move(r));
        }
        parts.push(std::move(j));
        return true;
    }

    std::optional<Reply> turn()
    {
        if (!song) {
            if (auto r = begin()) return r;
        } else if (const auto s = host::readSong(); !s || s->id != song) {
            return Reply::refused(code::changing);
        }
        for (const auto start = std::chrono::steady_clock::now(); !list.empty() && !looked;) {
            if (!shared) shared.emplace(), names = host::readTrackNames();
            looked = !shared->next();
            if (std::chrono::steady_clock::now() - start > kSlice) return std::nullopt;
        }
        for (const auto start = std::chrono::steady_clock::now(); next < list.size(); ++next) {
            if (std::chrono::steady_clock::now() - start > kSlice) return std::nullopt;
            if (!read(list[next])) return Reply::refused(code::changing);
        }
        for (const auto start = std::chrono::steady_clock::now(); patterns.next();)
            if (std::chrono::steady_clock::now() - start > kSlice) return std::nullopt;
        const std::optional<host::Track> t = host::readTrack(handle);
        Json out = Json::object().set("track", t ? toJson(messageOf(*t)) : Json()).set("total", total);
        const int64_t reached = first + listed;
        out.set("next", max && listed && reached <= total ? Json(reached) : Json()).set("parts", std::move(parts));
        if (moreParts) out.set("more_parts", moreParts);
        patterns.onto(out);
        if (part.empty() && !host::patternsMissing().empty()) out.set("patterns_unread", true);
        if (expression) out.set("expression", expressionRead(handle, offered, slots));
        else if (const auto map = host::mapOfTrack(handle)) out.set("expression_map", *map);
        if (const auto versions = host::versionsOf(handle); versions.size() > 1) {
            Json all = Json::array();
            for (const host::TrackVersion& v : versions) all.push(Json::object().set("version", (int64_t)all.items().size() + 1).set("name", v.name).set("active", v.active));
            out.set("versions", std::move(all));
        }
        return Reply::good(std::move(out));
    }
};

} // namespace

Work notes(const Request& r)
{
    Reader reader;
    reader.track = r.args["track"].str();
    reader.part = r.args["part"].str();
    reader.controller = r.args["controller"];
    reader.onlySelected = r.args["selected"].boolOr(false);
    reader.onlyOutside = r.args["outside"].boolOr(false);
    reader.slots = r.args["slots"].boolOr(false);
    reader.expression = reader.slots || r.args["expression"].boolOr(false);
    if (reader.track.empty() == reader.part.empty()) return inOneTurn(Reply::refused(code::badRequest));
    reader.fromBar = r.args["from_bar"].intOr(reader.fromBar);
    reader.toBar = r.args["to_bar"].intOr(reader.toBar);
    reader.first = std::max<int64_t>(r.args["first"].intOr(1), 1);
    reader.max = std::clamp<int64_t>(r.args["max"].intOr(reader.max), 0, 2000);
    return [reader = std::move(reader), turns = 0]() mutable -> std::optional<Reply> {
        ++turns;
        auto reply = reader.turn();
        if (reply) host::log("notes: " + (reply->ok ? std::to_string(reader.listed) + " of " + std::to_string(reader.total) + " note(s)" : reply->code) + " in " + std::to_string(turns) + " turn(s)");
        return reply;
    };
}

} // namespace cunductor::requests
