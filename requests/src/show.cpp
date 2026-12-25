// "show": selects and brings into sight. Nothing of it changes the project, so it works in every mode and is in no history.
//   args {"track":"t-..","from_bar":17,"to_bar":24}      {"part":"m-..","editor":true}      {"part":"m-..","select_notes":{"lowest":72}}
#include <algorithm>

#include "cunductor/edit_history.h"
#include "cunductor/host.h"
#include "cunductor/song.h"
#include "cunductor/song_part.h"
#include "cunductor/song_track.h"
#include "cunductor/view.h"
#include "list.h"
#include "steps/note_rule.h"

namespace cunductor::requests {
namespace {

// did: what came of it, as one word.
Reply told(const char* did, const std::string& why = {})
{
    Json out = Json::object().set("did", did);
    if (!why.empty()) out.set("why", why);
    return Reply::good(std::move(out));
}

Reply notThere(host::Found f) { return Reply::refused(f == host::Found::OldId ? code::oldId : f == host::Found::UnknownId ? code::unknownId : code::gone); }

// What came of one call of the view; none = the next one can follow.
std::optional<Reply> stops(host::Sight s)
{
    using S = host::Sight;
    switch (s) {
    case S::Busy: return told("busy", "something is open or going on in Cubase");
    case S::Typing: return told("busy", "the user is typing");
    case S::Gone: return told("gone", "it is not in the project any more");
    case S::Failed: return told("failed");
    default: return std::nullopt;
    }
}

// Selecting a part scrolls to its track only. Where the part is out of sight along the time, the window goes there: what it
// shall then show, as wide as it was. None = it is in sight, or what is shown cannot be told.
std::optional<std::pair<double, double>> spanToReach(uint64_t part)
{
    const std::optional<host::Part> p = host::readPart(part);
    const auto shown = host::visibleSpan();
    if (!p || !shown) return std::nullopt;
    const auto [a, b] = *shown;
    const double width = b - a, length = p->end - p->start;
    const bool begins = p->start >= a - host::kSamePlace && p->start < b - host::kSamePlace;
    const bool whole = begins && p->end <= b + host::kSamePlace;
    const bool fills = p->start <= a + host::kSamePlace && p->end >= b - host::kSamePlace;
    if (width <= 0 || whole || fills || (begins && length > width)) return std::nullopt;
    const double from = std::max(0.0, length < width ? (p->start + p->end - width) / 2 : p->start);
    return std::pair{ from, from + width };
}

Reply show(const Json& args)
{
    const std::string &part = args["part"].str(), &track = args["track"].str();
    const Json &select = args["select_notes"], &from = args["from_bar"], &to = args["to_bar"];
    if (const std::string why = host::viewMissing(); !why.empty()) return told("unavailable", why);
    if (part.empty() && track.empty() && from.isNull()) return told("bad_request", "it needs \"track\", \"part\" or \"from_bar\"");
    if (part.empty() && (select.isObject() || args["editor"].boolOr(false))) return told("bad_request", "\"select_notes\" and \"editor\" need a \"part\"");

    uint64_t partHandle = 0, trackHandle = 0;
    if (!part.empty()) {
        if (const host::Found f = host::findPart(part, partHandle); f != host::Found::Yes) return notThere(f);
    } else if (!track.empty()) {
        if (const host::Found f = host::findTrack(track, trackHandle); f != host::Found::Yes) return notThere(f);
    }
    host::Bars bars;
    std::optional<std::pair<double, double>> span;
    if (!from.isNull()) {
        const std::optional<host::Song> song = host::readSong();
        if (!song) return told("unavailable", "the bars cannot be read here");
        const int64_t first = from.intOr(INT64_MIN), last = to.isNull() ? first : to.intOr(INT64_MIN);
        if (first < song->firstBar || first > song->lastBar || last < first || last > song->lastBar)
            return told("bad_request", "the project goes from bar " + std::to_string(song->firstBar) + " to bar " + std::to_string(song->lastBar));
        const std::optional<host::Bar> a = bars.number((int)first), b = bars.number((int)last);
        if (!a || !b) return told("unavailable", "the bars cannot be read here");
        span = { a->start, b->start + b->length };
    }
    std::optional<std::vector<uint64_t>> notes;
    std::optional<std::pair<double, double>> there;
    if (select.isObject()) {
        const std::vector<host::Note> all = host::notesOf(partHandle);
        NoteWhich which;
        if (const std::string why = readWhich(select, all, bars, which); !why.empty()) return told("bad_request", why);
        notes.emplace();
        const std::optional<host::Part> p = host::readPart(partHandle);
        if (!p) return told("unavailable", "the part cannot be read");
        for (const host::Note& n : which.of(all, p->start, p->end)) notes->push_back(n.id);
        if (notes->empty()) return told("bad_request", "no note of the part fits \"select_notes\"");
    }

    // A dialog, a menu, a drag, or he types: what he does is not to be disturbed.
    std::string busy = host::notNow();
    if (busy.empty()) busy = host::undoNotNow();
    if (!busy.empty()) return told("busy", busy);

    bool unseen = false, kept = false;
    const auto did = [&](host::Sight s) {
        unseen |= s == host::Sight::NotSeen;
        kept |= s == host::Sight::Keeps;
        return stops(s);
    };
    if (partHandle) {
        // The editor first: it selects the part, and the notes are selected in what it shows.
        const bool editor = args["editor"].boolOr(notes.has_value());
        if (auto no = did(editor ? host::openEditor(partHandle) : host::selectPart(partHandle))) return std::move(*no);
        if (notes)
            if (auto no = did(host::selectNotes(partHandle, *notes))) return std::move(*no);
        if (!span) there = spanToReach(partHandle);
    } else if (trackHandle) {
        if (auto no = did(host::selectTrack(trackHandle))) return std::move(*no);
    }
    if (span)
        if (auto no = did(host::showSpan(span->first, span->second))) return std::move(*no);
    if (there)
        if (auto no = did(host::scrollAlong(there->first, there->second))) return std::move(*no);

    Reply reply = told(unseen ? "not_seen" : kept ? "editor_kept" : "shown");
    if (notes) reply.result.set("notes", (int64_t)notes->size());
    return reply;
}

} // namespace

Work show(const Request& r)
{
    return [args = r.args]() -> std::optional<Reply> {
        Reply reply = show(args);
        host::log("show: " + (reply.ok ? reply.result["did"].str() : std::string("refused")));
        return reply;
    };
}

} // namespace cunductor::requests
