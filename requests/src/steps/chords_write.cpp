// {"kind":"chords.write","chords":[[9,1,"Am"],[10,1,"F"],[11,1,"C"],[12,1,"G"]]}: they replace the chords from the first to the last
// of them, and the last one holds up to the next chord there is; or from "from" to "to", and at "to" the chord from before is back.
// Without chords that range is cleared.
#include <algorithm>
#include <iterator>
#include <tuple>

#include "../curve_values.h"
#include "cunductor/chords.h"
#include "cunductor/clean_text.h"
#include "cunductor/counted.h"
#include "cunductor/host.h"
#include "cunductor/song_track.h"
#include "cunductor/tempo.h"
#include "cunductor/track_names.h"
#include "cunductor/unseen.h"
#include "curve_args.h"
#include "lane_step.h"
#include "names.h"

namespace cunductor::requests {
namespace {

using curves::kNear;

struct ChordLane {
    using State = plan::Chords;
    using Item = host::Chord;
    static constexpr bool checksAll = false;

    static std::optional<State> read() { return host::readChords(); }
    static const State& items(const State& s) { return s; }
    static double placeOf(const Item& c) { return c.at; }
    static bool same(const Item& a, const Item& b) { return plan::same(a, b); }
    static bool whole(const State&, const State&) { return false; }

    static std::vector<Item> within(const State& s, const Span& at)
    {
        std::vector<Item> out;
        std::copy_if(s.begin(), s.end(), std::back_inserter(out), [&](const Item& c) { return at.has(c.at); });
        return out;
    }
    // others: see host::writeChords.
    static host::Outcome put(const State& s, const Span& at, std::vector<uint64_t>& others) { return host::writeChords(at.from, at.to, within(s, at), others); }
    static host::Outcome put(const State& s, const Span& at)
    {
        std::vector<uint64_t> others;
        return put(s, at, others);
    }
    static Words text(const State& s, const Span& at)
    {
        std::vector<Words> all;
        for (const Item& c : within(s, at)) all.push_back(panel::cleanText(c.name, 40));
        return all.empty() ? say("no chords") : listOf(all, 8);
    }
    static std::string record(const State& s, const Span& at)
    {
        host::Bars bars;
        const std::optional<host::Song> song = host::readSong();
        Json list = Json::array();
        for (const Item& c : within(s, at)) list.push(requests::placeOf(c.at, bars).push(c.name));
        Json out = Json::object().set("from", requests::placeOf(at.from, bars)).set("to", requests::placeOf(song ? std::min(at.to, song->length) : at.to, bars));
        if (!list.items().empty()) out.set("chords", std::move(list));
        return out.dump();
    }
    static Words noun() { return say("Chord track"); }
    static Words nowIs(const Words& text) { return say("the chords are {0} now", text); }
};

struct Follower {
    uint64_t track;
    uint64_t visit;                             // the host::visit() `track` is good for
    std::string name;
    std::optional<uint64_t> before, after;      // host::printOfTrack, around the write
    bool his = false;                           // he has changed something on it since, or nobody can tell
};

// Cubase gives the tracks that follow the chords other notes. Taken back, they are to have the old ones again.
class ChordStep final : public LaneStep<ChordLane> {
public:
    using LaneStep::LaneStep;

    edit::Progress write() override
    {
        std::vector<Follower> follow;
        if (host::anyFollows())
            for (const host::TrackNames::Row& r : host::readTrackNames().rows)
                if (host::followOf(r.track) != host::Follow::Off) follow.push_back({ r.track, host::visit(), r.name, host::printOfTrack(r.track), {} });
        const edit::Progress p = LaneStep::write();
        changed_->clear();
        for (Follower& f : follow)
            if (std::find(others_.begin(), others_.end(), f.track) != others_.end()) {
                f.after = host::printOfTrack(f.track);
                changed_->push_back(std::move(f));
            }
        return p;
    }
    edit::Progress putBack() override
    {
        for (Follower& f : *changed_) f.his = f.visit != host::visit() || host::printOfTrack(f.track) != f.after;
        const edit::Progress p = LaneStep::putBack();
        left_.clear();
        for (const Follower& f : *changed_)
            if (!f.his && host::printOfTrack(f.track) != f.before) left_.push_back(panel::cleanText(f.name, 100));
        return p;
    }
    std::optional<edit::Reading> readPutBack() override
    {
        std::optional<edit::Reading> r = LaneStep::readPutBack();
        if (r && r->result == edit::Result::Applied && !left_.empty())
            r->detail = say("the notes of {0} did not come back", listOf(left_, 6));
        return r;
    }
    std::shared_ptr<const std::vector<Follower>> changedTracks() const { return changed_; }

private:
    host::Outcome put(const plan::Chords& state) override { return ChordLane::put(state, at_, others_); }

    std::vector<uint64_t> others_;
    const std::shared_ptr<std::vector<Follower>> changed_ = std::make_shared<std::vector<Follower>>();
    std::vector<Words> left_;
};

} // namespace

MadeStep chordsWrite(const Json& args, TaskDraft& draft)
{
    const auto lane = laneOf<ChordLane>(draft);
    if (!lane || !draft.song()) return noStep("unavailable", "The chords cannot be written here: " + (host::globalMissing().empty() ? std::string("they cannot be read") : host::globalMissing()) + '.');
    const Json &list = args["chords"], &from = args["from"], &to = args["to"];
    if (!list.isNull() && (!list.isArray() || list.items().empty())) return noStep("bad_step", "\"chords\" is a list of [bar, beat, name], for example [[9, 1, \"Am\"], [10, 1, \"F\"]].");
    if (list.isNull() && (from.isNull() || to.isNull())) return noStep("bad_step", "It needs \"chords\", or \"from\" and \"to\" to clear that range.");
    plan::Chords fresh;
    for (size_t i = 0; !list.isNull() && i < list.items().size(); ++i) {
        const std::vector<Json>& v = list.items()[i].items();
        const std::string which = "Chord " + std::to_string(i + 1);
        if (v.size() != 3 || !v[2].isString()) return noStep("bad_step", which + " is not [bar, beat, name].");
        double at = 0;
        if (const std::string why = readPlace(v[0], v[1], draft.bars, at); !why.empty()) return noStep("out_of_range", which + ": " + why + '.');
        std::optional<host::Chord> c = host::chordCalled(v[2].str());
        if (!c) return noStep("bad_chord", which + ": " + v[2].dump() + " is no chord Cubase has. Write them like \"Am\", \"F#m7\", \"Bbmaj7\", \"G/B\", \"Dsus4\", or \"N.C.\" for no chord.");
        c->at = at;
        if (!fresh.empty() && at < fresh.back().at + kNear) return noStep("bad_step", which + " is not after the one before it.");
        fresh.push_back(std::move(*c));
    }
    double start = fresh.empty() ? 0 : fresh.front().at, stop = fresh.empty() ? 0 : fresh.back().at;
    for (const auto& [j, at, name] : { std::tuple(&from, &start, "from"), std::tuple(&to, &stop, "to") })
        if (!j->isNull()) {
            const std::string why = j->items().size() == 2 ? readPlace(j->items()[0], j->items()[1], draft.bars, *at) : "it is [bar, beat]";
            if (!why.empty()) return noStep("bad_step", '"' + std::string(name) + "\": " + why + '.');
        }
    const double end = draft.song()->length;
    if (start < 0 || stop > end + host::kSamePlace || (!fresh.empty() && fresh.back().at > end - host::kSamePlace))
        return noStep("out_of_range", "The project goes from bar " + std::to_string(draft.song()->firstBar) + " to bar " + std::to_string(draft.song()->lastBar) + '.');
    const bool stay = to.isNull();
    if (stay ? stop < start - kNear : stop < start + kNear) return noStep("bad_step", "\"to\" has to be after \"from\".");
    if (!fresh.empty() && (fresh.front().at < start - kNear || (!stay && fresh.back().at > stop - kNear))) return noStep("bad_step", "A chord lies outside \"from\" and \"to\".");

    const plan::Chords& now = lane->states.back();
    plan::Chords wanted = plan::chords(now, start, stop, fresh, stay, end);
    // The last one goes up to the next chord.
    const auto next = std::find_if(now.begin(), now.end(), [&](const host::Chord& c) { return c.at > stop + kNear; });
    const Span shown{ start, !stay ? stop : next == now.end() ? plan::kWhole : next->at };

    edit::Description d;
    d.noun = say("chord");
    d.count = (int32_t)std::max(fresh.size(), size_t(1));
    const Words range = rangeText(start, std::min(shown.to, end), draft.bars, shown.to > end);
    d.target = { say("Chord track"), range };
    d.title = say(texts::kPair, say("Chords"), range);
    const size_t before = ChordLane::within(now, shown).size();
    d.old.text = before ? ChordLane::text(now, shown) : Words();
    d.wanted.text = fresh.empty() ? say("cleared") : ChordLane::text(fresh, shown);
    if (before) d.oldCurve = ChordLane::record(now, shown);
    if (fresh.empty()) {
        d.action = edit::Action::Delete;
        d.replaces = true;
        d.count = (int32_t)before;
    } else {
        d.newCurve = ChordLane::record(wanted, shown);
        if (!before) d.action = edit::Action::Create;
        else d.replaces = d.overwrites = true, d.brief = d.wanted.text;
    }
    std::vector<Words> follow;
    if (host::anyFollows())
        for (const host::TrackNames::Row& r : draft.tracks().rows)
            if (host::followOf(r.track) != host::Follow::Off) follow.push_back(trackLabel(r.name, draft.tracks().spot(r.track)));
    if (!follow.empty()) d.note = say("Follow the Chord track: {0}", listOf(follow, 6));

    if (!plans(*lane, std::move(wanted), d, draft)) return noStep("no_change", fresh.empty() ? "There are no chords there." : "The Chord track has these chords there already.");
    auto step = std::make_unique<ChordStep>(lane, std::move(d), draft.edit());
    // The notes of these are not as they were: the client reads them anew.
    const auto found = [changed = step->changedTracks()] {
        Json tracks = Json::array();
        for (const Follower& f : *changed) {
            Json t = Json::object();
            if (f.visit == host::visit()) t.set("track", host::trackId(f.track));
            tracks.push(t.set("name", f.name));
        }
        return tracks.items().empty() ? Json::object() : Json::object().set("changed_tracks", std::move(tracks));
    };
    return { std::move(step), {}, {}, {}, {}, {}, {}, found };
}

} // namespace cunductor::requests
