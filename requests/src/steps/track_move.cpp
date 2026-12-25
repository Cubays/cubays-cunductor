// {"kind":"track.move","track":"$bass","above":"t-.."}      or "below", or "folder":"t-.." (to its end) or "folder":"none" (out of it);
// without any of them to the end of the folder it is in
#include <algorithm>

#include "cunductor/host.h"
#include "cunductor/mixer.h"
#include "cunductor/song_track.h"
#include "list.h"
#include "old_and_new.h"
#include "track_output.h"
#include "cunductor/texts.h"

namespace cunductor::requests {
namespace {

using Rows = std::vector<host::TrackNames::Row>;

struct Move {
    ThingRef track;
    TrackPlace from, to;
    std::shared_ptr<RowOrder> order;        // of the whole task
};

// Whether the tracks that are in both lists stand in the same order in them.
bool sameOrder(const std::vector<uint64_t>& a, const std::vector<uint64_t>& b)
{
    const auto shared = [](std::vector<uint64_t> of, const std::vector<uint64_t>& with) {
        std::erase_if(of, [&](uint64_t t) { return std::find(with.begin(), with.end(), t) == with.end(); });
        return of;
    };
    return shared(a, b) == shared(b, a);
}

Rows::const_iterator rowOf(const Thing& t, const Rows& rows)
{
    return std::find_if(rows.begin(), rows.end(), [&](const auto& r) { return r.track == t.handle; });
}

bool liesIn(const TrackPlace& place, uint64_t folder)
{
    if (place.in.own) return false;                 // nobody knows which one that is
    return place.folder ? atHand(*place.folder) && place.folder->handle == folder : !folder;
}

uint64_t handleOf(const ThingRef& t) { return t && atHand(*t) ? t->handle : 0; }

// The neighbour of a track says little when the task moves that one too, so all that he sees with it in its folder are looked at first. Once he
// has moved tracks himself, its neighbours decide: above from.above (NULL: at the end) it is where it was, and it is where the task
// has left it while one of those it had then is still next to it. In a third folder he has put it there.
OldAndNew::Now placeNow(const Move& m)
{
    using Now = OldAndNew::Now;
    const Rows rows = host::readTrackNames().rows;
    const auto itself = rowOf(*m.track, rows);
    if (itself == rows.end()) return Now::Gone;
    const bool inTo = liesIn(m.to, itself->folder), inFrom = liesIn(m.from, itself->folder);
    if (m.from.in.own) return inTo ? Now::New : Now::Old;       // not moved yet: see write()
    if (!inTo && !inFrom) return Now::Other;

    const auto beside = [&](const auto& r) { return r.folder == itself->folder && r.upper == itself->upper; };
    std::vector<uint64_t> now, after, before;
    for (const auto& r : rows) if (beside(r)) now.push_back(r.track);
    for (const auto& [from, to] : { std::pair{ &m.order->after, &after }, std::pair{ &m.order->before, &before } })
        for (const RowOrder::Row& r : *from) {
            const uint64_t handle = r.thing ? r.thing->handle : r.handle;
            if (std::none_of(rows.begin(), rows.end(), [&](const auto& x) { return x.track == handle && !beside(x); })) to->push_back(handle);
        }
    const auto at = std::find(now.begin(), now.end(), m.track->handle);
    const uint64_t below = at + 1 == now.end() ? 0 : at[1];
    const auto then = std::find(after.begin(), after.end(), m.track->handle);
    const auto asLeft = [&] {
        if (then == after.end()) return false;
        const bool sameAbove = (at == now.begin() ? 0 : at[-1]) == (then == after.begin() ? 0 : then[-1]);
        return sameAbove || below == (then + 1 == after.end() ? 0 : then[1]);
    };
    if (!(m.from.in == m.to.in)) {                  // which folder it is in says which of the two it can be
        if (inTo) return sameOrder(now, after) || asLeft() ? Now::New : Now::Other;
        return sameOrder(now, before) || below == handleOf(m.from.above) ? Now::Old : Now::Other;
    }
    const bool old = sameOrder(now, before), moved = sameOrder(now, after);
    if (old != moved) return old ? Now::Old : Now::New;
    if (below == handleOf(m.from.above)) return Now::Old;
    return asLeft() ? Now::New : Now::Other;
}

ThingRef found(uint64_t handle, const Rows& rows)
{
    const auto r = std::find_if(rows.begin(), rows.end(), [&](const auto& x) { return x.track == handle; });
    if (r == rows.end()) return nullptr;
    auto t = std::make_shared<Thing>();
    t->handle = handle;
    t->visit = host::visit();
    t->channel = host::channelOf(handle);
    t->name = t->label = r->name;
    t->type = r->type;
    t->isFolder = t->type == "folder" || t->type == "instrument_stack";
    return t;
}

host::Outcome put(Move& m, bool there)
{
    const Rows rows = host::readTrackNames().rows;
    const auto itself = rowOf(*m.track, rows);
    if (there && m.from.in.own && itself != rows.end()) {       // now it shows where Cubase has put it
        const auto next = std::find_if(itself + 1, rows.end(), [&](const auto& r) { return r.folder == itself->folder; });
        m.from = { { itself->folder, nullptr, false }, found(itself->folder, rows), next == rows.end() ? nullptr : found(next->track, rows) };
    }
    const TrackPlace& to = there ? m.to : m.from;
    if (to.above && !atHand(*to.above)) return { false, say("the track it was above cannot be found any more") };
    if (to.folder && !atHand(*to.folder)) return { false, say("the folder it was in cannot be found any more") };
    const uint64_t folder = to.folder ? to.folder->handle : 0, above = to.above ? to.above->handle : 0;
    return itself != rows.end() && itself->folder == folder ? host::moveTrack(m.track->handle, above) : host::placeTrack(m.track->handle, folder, above);
}

// `other`: into another folder, or out of one.
Words titleOf(const Words& track, const TrackPlace& to, bool other)
{
    if (!other) return to.above ? say("Move track {0} above {1}", track, to.above->label) : to.folder ? say("Move track {0} to the end of its folder", track) : say("Move track {0} to the end of the track list", track);
    if (to.folder) return to.above ? say("Move track {0} into {1}, above {2}", track, to.folder->label, to.above->label) : say("Move track {0} into {1}", track, to.folder->label);
    return to.above ? say("Move track {0} out of its folder, above {1}", track, to.above->label) : say("Move track {0} out of its folder", track);
}

} // namespace

MadeStep trackMove(const Json& args, TaskDraft& draft)
{
    if (!draft.song()) return noStep("unavailable", "Tracks cannot be moved here: " + host::arrangeMissing() + '.');
    const Meant track = trackMeant(args["track"].str(), draft);
    if (!track.thing) return noStep(track.reason, track.why);
    const ThingRef t = track.thing;
    if (t->type == "instrument_stack") return noStep("wrong_kind", "Instrument stacks cannot be moved here.");
    const TrackPlace from = placeOf(t, draft);
    const PlaceMeant meant = placeMeant(args, t, { from.in, from.folder, nullptr }, draft);
    if (!meant.place) return noStep(meant.reason, meant.why);
    const TrackPlace& to = *meant.place;
    if (to.in.own) return noStep("bad_step", "The new track goes to the end of the folder Cubase keeps for its kind already. Say where else with \"above\", \"below\" or \"folder\".");
    const bool other = !(from.in == to.in);
    if (const std::string why = host::placesMissing(); other && !why.empty()) return noStep("unavailable", "This cannot be done here: " + why + '.');
    if (!draft.claim("place of track " + keyOf(t))) return noStep("twice", "An earlier step of this task moves this track already.");
    if (!other && from.above == to.above) {
        if (draft.newTracks) return noStep("twice", "An earlier step of this task makes a track, and that one may go between: move this track in a second task.");
        return noStep("no_change", "The track is there already.");
    }

    OldAndNew v;
    v.thing = t;
    v.shown.noun = say("track");
    v.shown.target = { t->label };
    v.shown.title = titleOf(t->label, to, other);
    const bool whole = other || from.in.own;
    v.shown.old.text = whole ? wordsFor(from) : from.above ? say("above {0}", from.above->label) : say("at the end");
    v.shown.wanted.text = whole ? wordsFor(to) : to.above ? say("above {0}", to.above->label) : say("at the end");
    for (const ThingRef& need : { t, to.above, to.folder })
        if (need && need->made && std::find(v.shown.needs.begin(), v.shown.needs.end(), need->step) == v.shown.needs.end()) v.shown.needs.push_back(need->step);
    v.other = say("the track was moved");
    v.shows = [] { return say("another place in the track list"); };
    putInOrder(t, to, draft);
    const auto move = std::make_shared<Move>(Move{ t, from, to, draft.order });
    const auto outputs = std::make_shared<TrackOutputs>();     // only into a folder or out of one does Cubase change them
    v.set = [move, outputs, other, moved = draft.rowsMoved](bool there) {
        if (other) there ? outputs->note(move->track->handle) : outputs->going();
        const host::Outcome o = put(*move, there);
        if (o.ok) *moved = true;
        return o;
    };
    v.now = [move, outputs] {
        const OldAndNew::Now now = placeNow(*move);
        if (now == OldAndNew::Now::New) outputs->moved();
        return now;
    };
    v.setAgain = [outputs] { return outputs->setAgain(); };
    v.missing = [outputs] { return outputs->missing(); };
    draft.touches(t);
    return { oldAndNew(std::move(v), draft.edit()), {}, {}, {}, {}, {}, {} };
}

} // namespace cunductor::requests
