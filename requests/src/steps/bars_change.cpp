// {"kind":"bars.insert","bar":17,"bars":4}, {"kind":"bars.remove","from_bar":17,"to_bar":20},
// {"kind":"bars.copy","from_bar":1,"to_bar":8,"bar":17,"over":false}: a stretch of the song with all that lies in it, of every track
// or of "tracks"
#include <algorithm>
#include <cmath>
#include <limits>

#include "cunductor/audio_event.h"
#include "cunductor/bars.h"
#include "cunductor/counted.h"
#include "cunductor/host.h"
#include "cunductor/song_part.h"
#include "cunductor/song_track.h"
#include "cunductor/texts.h"
#include "curve_seams.h"
#include "list.h"
#include "names.h"

namespace cunductor::requests {
namespace {

constexpr int64_t kMostBars = 999;
constexpr size_t kMostNamed = 20;       // tracks in the answer
constexpr double kToTheEnd = std::numeric_limits<double>::infinity();

struct Lies {
    uint64_t id;
    double start, end;
    bool operator==(const Lies&) const = default;
};
std::vector<Lies> on(uint64_t track)
{
    std::vector<Lies> all;
    for (const uint64_t id : host::partsOf(track))
        if (const auto p = host::readPart(id)) all.push_back({ id, p->start, p->end });
    for (const host::AudioEvent& e : host::eventsOf(track)) all.push_back({ e.id, e.start, e.end });
    return all;
}
bool within(const Lies& p, double from, double to) { return p.end > from + host::kSamePlace && p.start < to - host::kSamePlace; }

struct Bars {
    std::vector<ThingRef> tracks;               // empty = the whole song
    std::function<host::Outcome(const std::vector<uint64_t>& tracks)> make;
    double from = 0, to = 0, behind = kToTheEnd;            // a track that has something in here or behind, and is as before, was left alone
    std::optional<double> copiedTo;
    std::string moved;                          // how far what is behind has moved, "" = it has not
    std::vector<double> seams;                  // where bars meet afterwards that did not meet before
    edit::Description shown;
    std::vector<host::Bar> bars;
};

class BarsStep final : public edit::Step {
public:
    struct Told {
        bool there = false;
        std::vector<std::string> leftAlone, changed;    // names of tracks
        int touched = 0;
        Json jumps = Json::object();            // the curves that jump at a seam
        host::Marked copies;                    // the parts and audio events that a copy has made
    };
    // Behind the last thing of the song all bars are empty already: Cubase does nothing then, and there is nothing to undo.
    static bool nothingMoved(const Told& told, const SongEdit& edit) { return edit.leftNoRow() && !told.touched; }
    BarsStep(Bars what, std::shared_ptr<Told> told, std::shared_ptr<SongEdit> edit) : what_(std::move(what)), told_(std::move(told)), edit_(std::move(edit)) {}

    edit::Description describe() const override { return what_.shown; }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }
    Words onlyByUndo() override { return edit::undoBringsItBack(); }

    edit::Check check() override
    {
        if (const Words why = edit_->cannot(); !why.empty()) return refuses(why);
        if (const Words other = otherBars(what_.bars); !other.empty()) return changed(other);
        for (const ThingRef& t : what_.tracks)
            if (const edit::Check c = ready(*t, *edit_); c.verdict != edit::Check::Verdict::Go) return c;
        return goes();
    }
    edit::Progress write() override
    {
        std::vector<uint64_t> named, all, reached;
        for (const ThingRef& t : what_.tracks) named.push_back(t->handle);
        const host::TrackNames names = host::readTrackNames();
        for (const host::TrackNames::Row& r : names.rows) {
            all.push_back(r.track);
            bool in = named.empty();
            for (uint64_t t = r.track; t && !in; t = names.folderOf(t)) in = std::find(named.begin(), named.end(), t) != named.end();
            if (in) reached.push_back(r.track);
        }
        std::vector<std::vector<Lies>> before;
        for (const uint64_t t : all) before.push_back(on(t));
        const host::Outcome o = what_.make(named);
        if (!o.ok) return progressOf(o);
        *told_ = { true };
        curvesThatJump(told_->jumps, reached, what_.seams);
        for (size_t i = 0; i < all.size(); ++i) {
            if (what_.copiedTo) noteCopies(all[i], before[i]);
            if (on(all[i]) != before[i]) ++told_->touched, told_->changed.push_back(names.rows[i].name);
            else if (named.empty() && std::any_of(before[i].begin(), before[i].end(), [&](const Lies& p) { return within(p, what_.from, what_.to) || within(p, what_.behind, kToTheEnd); }))
                if (const std::optional<host::Track> t = host::readTrack(all[i])) told_->leftAlone.push_back(t->name);
        }
        return progressOf(o);
    }
    std::optional<edit::Reading> readBack() override { return edit::Reading{ edit::Result::Applied, std::nullopt, {} }; }       // the core has looked at all of it

    void undone() override { told_->there = false; }
    std::optional<bool> there() override
    {
        if (const std::optional<bool> done = edit_->isDone()) told_->there = *done;
        return told_->there;
    }
    edit::Check checkPutBack(bool) override
    {
        if (nothingMoved(*told_, *edit_)) told_->there = false;
        return there() == false ? nothingThere() : goes();
    }
    edit::Progress putBack() override { return { edit::Progress::Status::Nothing, edit::undoBringsItBack() }; }
    std::optional<edit::Reading> readPutBack() override { return edit::Reading{ there() == false ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt, {} }; }

private:
    void noteCopies(uint64_t track, const std::vector<Lies>& before)
    {
        const auto isNew = [&](const Lies& p) {
            return within(p, *what_.copiedTo, *what_.copiedTo + what_.to - what_.from) && std::none_of(before.begin(), before.end(), [&](const Lies& b) { return b.id == p.id; });
        };
        for (const Lies& p : on(track))
            if (isNew(p)) (host::readPart(p.id) ? told_->copies.parts : told_->copies.events).push_back(p.id);
    }

    const Bars what_;
    const std::shared_ptr<Told> told_;
    const std::shared_ptr<SongEdit> edit_;
};

// What every one of them begins with. Empty = it goes on.
std::optional<MadeStep> begin(const Json& args, TaskDraft& draft, Bars& w)
{
    if (const std::string why = host::barsMissing(); !why.empty() || !draft.song()) return noStep("unavailable", "Bars cannot be inserted, removed or copied here: " + (why.empty() ? host::arrangeMissing() : why) + '.');
    if (draft.step) return noStep("bad_step", kAlone);
    if (!args["tracks"].isNull() && args["tracks"].items().empty()) return noStep("bad_step", "\"tracks\" names at least one track. Left out, it is the whole song.");
    for (const Json& ref : args["tracks"].items()) {
        const Meant t = trackMeant(ref.str(), draft);
        if (!t.thing) return noStep(t.reason, t.why);
        if (std::find(w.tracks.begin(), w.tracks.end(), t.thing) != w.tracks.end()) return noStep("bad_step", "\"tracks\" names the same track twice.");
        w.tracks.push_back(t.thing);
    }
    return std::nullopt;
}

// The place before which something goes in; also right behind the last bar.
std::string placeOf(const Json& bar, TaskDraft& draft, host::Bar& out)
{
    const host::Song& song = *draft.song();
    const int64_t number = bar.intOr(INT64_MIN);
    if (number >= song.firstBar && number <= (int64_t)song.lastBar + 1)
        if (const auto b = draft.bars.number((int)number); b && b->start <= song.length + host::kSamePlace) return out = *b, std::string();
    return "\"bar\" goes from " + std::to_string(song.firstBar) + " to " + std::to_string(song.lastBar) + ", or " + std::to_string(song.lastBar + 1) + " for right behind the last one.";
}

Json namesOf(const std::vector<std::string>& all)
{
    Json names = Json::array();
    for (size_t i = 0; i < all.size() && i < kMostNamed; ++i) names.push(all[i]);
    if (all.size() > kMostNamed) names.push("and " + std::to_string(all.size() - kMostNamed) + " more");
    return names;
}

std::string shiftOf(int64_t bars, int from, const char* how)
{
    return "what was in bar " + std::to_string(from) + " and behind it starts " + std::to_string(bars) + (bars == 1 ? " bar " : " bars ") + how;
}

MadeStep finish(Bars w, Words title, int64_t bars, int last, TaskDraft& draft)
{
    edit::Description& d = w.shown;
    std::vector<Words> labels;
    for (const ThingRef& t : w.tracks) labels.push_back(t->label);
    const Words where = labels.empty() ? say("Whole project") : listOf(labels, 3);
    d.noun = say("bar");
    d.count = (int32_t)bars;
    d.target = { where };
    d.title = labels.empty() ? std::move(title) : say("{0} on {1}", title, where);
    d.note = say("Put back only as the newest change");
    draft.alone = true;
    const auto told = std::make_shared<BarsStep::Told>();
    const std::string moved = w.moved;
    // Bars that go in or out only shift what lies behind them. With "tracks" those rows say where.
    if (!w.copiedTo) for (const ThingRef& t : w.tracks) draft.touches(t);
    else draft.touches([told, visit = host::visit()](host::Marked& all) {
        if (visit != host::visit()) return;             // the numbers are of then
        all.parts.insert(all.parts.end(), told->copies.parts.begin(), told->copies.parts.end());
        all.events.insert(all.events.end(), told->copies.events.begin(), told->copies.events.end());
    });
    return { std::make_unique<BarsStep>(std::move(w), told, draft.edit()), {}, {}, {}, {}, {}, {}, [told, edit = draft.edit(), last, moved] {
                Json j = Json::object();
                if (!told->there) return j;
                j.set("tracks_changed", told->touched);
                if (!told->changed.empty()) j.set("changed_on", namesOf(told->changed));
                if (!told->leftAlone.empty()) j.set("locked_and_left_alone", namesOf(told->leftAlone));
                if (const std::optional<host::Song> song = host::readSong()) j.set("last_bar", song->lastBar);
                if (BarsStep::nothingMoved(*told, *edit))
                    return j.set("nothing_moved", "There was nothing in these bars or behind them, so Cubase had nothing to move: they were empty before and are empty now.");
                if (!moved.empty()) j.set("moved", moved);
                for (const auto& [key, v] : told->jumps.members()) j.set(key, v);
                return j.set("read_again", "Bars from " + std::to_string(last) + " on are others now, and parts and events that were cut or copied have new ids: read again before the next step.");
            } };
}

} // namespace

MadeStep barsInsert(const Json& args, TaskDraft& draft)
{
    Bars w;
    if (auto no = begin(args, draft, w)) return std::move(*no);
    host::Bar at;
    if (std::string why = placeOf(args["bar"], draft, at); !why.empty()) return noStep("out_of_range", std::move(why));
    const int64_t bars = args["bars"].intOr(0);
    if (bars < 1 || bars > kMostBars) return noStep("bad_step", "\"bars\" is 1 to " + std::to_string(kMostBars) + '.');
    // New bars have the signature that holds before the place.
    const host::Bar like = at.number > draft.song()->firstBar ? draft.bars.number(at.number - 1).value_or(at) : at;
    w.make = [start = at.start, length = like.length * (double)bars](const std::vector<uint64_t>& tracks) { return host::insertTime(start, length, tracks); };
    w.behind = at.start;
    w.moved = shiftOf(bars, at.number, "later");
    w.seams = { at.start, at.start + like.length * (double)bars };
    w.bars = { like, at };
    w.shown.action = edit::Action::Create;
    w.shown.wanted.text = barRange(at.number, at.number + (int)bars - 1);
    return finish(std::move(w), say("Insert {0} at {1}", plural(bars, say("bar")), barRange(at.number, at.number)), bars, at.number, draft);
}

MadeStep barsRemove(const Json& args, TaskDraft& draft)
{
    Bars w;
    if (auto no = begin(args, draft, w)) return std::move(*no);
    BarRange range;
    if (const std::string why = readBars(args["from_bar"], args["to_bar"], draft.bars, range); !why.empty()) return noStep("out_of_range", why + '.');
    std::vector<uint64_t> tracks;
    for (const ThingRef& t : w.tracks) tracks.push_back(t->handle);
    if (tracks.empty())
        for (const host::TrackNames::Row& r : draft.tracks().rows) tracks.push_back(r.track);
    size_t parts = 0;
    for (const uint64_t t : tracks)
        for (const Lies& p : on(t)) parts += within(p, range.start, range.end);
    w.make = [from = range.start, to = range.end](const std::vector<uint64_t>& all) { return host::removeTime(from, to, all); };
    w.behind = range.start;
    w.moved = shiftOf(range.last.number - range.first.number + 1, range.last.number + 1, "earlier");
    w.seams = { range.start };
    w.bars = { range.first, range.last };
    const Words bars = barRange(range.first.number, range.last.number);
    w.shown.action = edit::Action::Delete;
    w.shown.replaces = true;
    w.shown.old.text = say(texts::kPair, bars, plural((int64_t)parts, say("part")));
    return finish(std::move(w), say("Remove {0}", bars), range.last.number - range.first.number + 1, range.first.number, draft);
}

MadeStep barsCopy(const Json& args, TaskDraft& draft)
{
    Bars w;
    if (auto no = begin(args, draft, w)) return std::move(*no);
    BarRange range;
    if (const std::string why = readBars(args["from_bar"], args["to_bar"], draft.bars, range); !why.empty()) return noStep("out_of_range", why + '.');
    host::Bar at;
    if (std::string why = placeOf(args["bar"], draft, at); !why.empty()) return noStep("out_of_range", std::move(why));
    const bool over = args["over"].boolOr(false);
    const int64_t bars = range.last.number - range.first.number + 1;
    w.make = [from = range.start, to = range.end, start = at.start, over](const std::vector<uint64_t>& all) { return host::copyTime(from, to, start, over, all); };
    w.from = range.start, w.to = range.end, w.copiedTo = at.start;
    w.seams = { at.start, at.start + range.end - range.start };
    if (!over) w.behind = at.start, w.moved = shiftOf(bars, at.number, "later");
    w.bars = { range.first, range.last, at };
    w.shown.action = edit::Action::Create;
    w.shown.replaces = over;
    w.shown.wanted.text = barRange(at.number, at.number + (int)bars - 1);
    if (over) w.shown.wanted.text = say(texts::kPair, w.shown.wanted.text, say("on top of what is there"));
    return finish(std::move(w), say("Copy {0} to {1}", barRange(range.first.number, range.last.number), barRange(at.number, at.number)), bars, at.number, draft);
}

} // namespace cunductor::requests
