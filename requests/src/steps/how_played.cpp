#include "how_played.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "cunductor/counted.h"
#include "cunductor/song_track.h"
#include "cunductor/texts.h"
#include "heard_in.h"
#include "list.h"

namespace cunductor::requests {
namespace {

using host::Played;

std::string placeKey(const host::Note& n) { return std::to_string(n.pitch) + '@' + std::to_string(std::lround(n.start * 480)); }

std::vector<std::pair<int, std::vector<host::Held>>> rangesOf(const Thing& part)
{
    std::vector<std::pair<int, std::vector<host::Held>>> out;
    const std::optional<host::Part> p = host::readPart(part.handle);
    const std::optional<std::string> map = p ? host::mapOfTrack(p->track) : std::nullopt;
    if (!map) return out;
    std::set<int> groups;
    for (const host::Articulation& a : host::articulationsOf(*map))
        if (a.direction) groups.insert(a.mark.group);
    for (const int g : groups) {
        out.push_back({ g, host::heldIn(part.handle, g, p->start, p->end) });
        for (host::Held& h : out.back().second) h.at -= p->start;
    }
    return out;
}

class PlayedStep final : public edit::Step {
public:
    PlayedStep(PlayedChange change, std::shared_ptr<SongEdit> edit) : is_(std::move(change)), part_(is_.part), heard_(*part_), edit_(std::move(edit)) {}

    edit::Description describe() const override
    {
        edit::Description d = is_.shown;
        d.warning = heard_.warning(say("the change will be heard"));
        return d;
    }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }

    edit::Check check() override
    {
        if (const Words why = edit_->cannot(); !why.empty()) return refuses(why);
        if (!part_->handle) return later();
        if (const edit::Check c = ready(*part_, *edit_); c.verdict != edit::Check::Verdict::Go) return c;
        if (const Words other = otherBars(is_.bars); !other.empty()) return changed(other);
        return heard_.asShown(*part_, *edit_) ? goes() : changed(otherCopies());
    }
    edit::Progress write() override
    {
        const std::vector<host::Note> notes = is_.which.of(host::notesOf(part_->handle), part_->start, part_->end);
        if (notes.size() != is_.notes) return { edit::Progress::Status::Nothing, say("there are other notes in the part than when this was shown") };
        notes_ = idsOf(notes);
        const std::vector<std::optional<Played>> was = host::played(part_->handle, notes_);
        if (std::any_of(was.begin(), was.end(), [](const auto& p) { return !p; })) return { edit::Progress::Status::Nothing, say("the notes cannot be changed now") };
        map_ = mapNow();
        const host::Outcome o = is_.write(part_->handle, notes);
        if (!o.ok) return progressOf(o);
        const std::vector<std::optional<Played>> now = host::played(part_->handle, notes_);
        before_.clear(), left_.clear();
        for (size_t i = 0; i < notes_.size(); ++i) {
            part_->playedBefore.try_emplace(notes_[i], *was[i]);
            before_.push_back(is_.scope.of(*was[i]));
            left_.push_back(now[i] ? is_.scope.of(*now[i]) : Played());
        }
        notePlayed(*part_);
        notePlaces(*part_, part_->start);
        visit_ = part_->visit;
        return progressOf(o);
    }
    // That Cubase took every value was looked at in the write itself: a later step of this task may have deleted the notes.
    std::optional<edit::Reading> readBack() override
    {
        if (atHand(*part_) && host::readPart(part_->handle)) return edit::Reading{ edit::Result::Applied, std::nullopt, {} };
        return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("{0} is not in the project any more", say("the part")) };
    }

    void undone() override { there_ = false; }
    std::optional<bool> there() override
    {
        if (!atHand(*part_) || visit_ != part_->visit) return there_;
        if (otherMap()) return mapIsBack(*part_, map_) ? there_ = false : there_;
        const Now now = look();
        if (now.deleted && !now.found) return there_;       // a later step of this task has deleted all of them: they say nothing
        return there_ = now.found && (there_ == false ? !now.ours.empty() : now.old < now.found);
    }

    edit::Check checkPutBack(bool over) override
    {
        if (there() == false) return nothingThere();
        if (!atHand(*part_)) return refuses(whyNotAtHand(*part_, say("the part")));
        if (visit_ != part_->visit) return refuses(notFoundAgain(say("the notes")));
        const std::optional<host::Part> p = host::readPart(part_->handle);
        if (!p) return refuses(say("{0} is not in the project any more", say("the part")));
        if (p->locked) return refuses(say("{0} is locked in Cubase", say("the part")));
        if (otherMap()) return refuses(say("the track has another expression map now"));
        const Now now = look();
        if (now.deleted && !now.found) return nothingThere();
        Since since;
        if (now.ours.empty()) since.was(is_.changed);
        since.add(heard_.putBack(*part_, say("would be changed too")));
        going_ = now.ours;
        if (over) going_.insert(going_.end(), now.his.begin(), now.his.end());
        stay_ = over ? 0 : now.his.size() + now.lost;
        edit::Check c = since.check(over);
        if (c.verdict == edit::Check::Verdict::Go && stay_) {
            const Words notes = plural((int64_t)stay_, say("note"));
            c.detail = stay_ == 1 ? say("{0} was changed or deleted since and stays", notes) : say("{0} were changed or deleted since and stay", notes);
        }
        if (now.his.empty()) return c;
        return withHis(std::move(c), { textOf(now.hisPlayed, is_.text), {} });
    }
    edit::Progress putBack() override
    {
        std::vector<uint64_t> ids;
        std::vector<Played> like;
        const std::vector<std::optional<Played>> now = host::played(part_->handle, notes_);
        for (const size_t i : going_) {
            if (!now[i]) continue;
            ids.push_back(notes_[i]);
            like.push_back(is_.scope.with(*now[i], before_[i]));
        }
        return progressOf(host::playLike(part_->handle, ids, like));
    }
    std::optional<edit::Reading> readPutBack() override
    {
        const std::vector<std::optional<Played>> now = host::played(part_->handle, notes_);
        const bool went = std::all_of(going_.begin(), going_.end(), [&](size_t i) { return !now[i] || samePlayed(is_.scope.of(*now[i]), before_[i]); });
        return edit::Reading{ !went ? edit::Result::NotConfirmed : stay_ ? edit::Result::Partly : edit::Result::Applied, std::nullopt, {} };
    }

private:
    struct Now {                        // of notes_, by their places
        size_t found = 0, old = 0;      // of those it changed; as they were before
        size_t deleted = 0, lost = 0;   // by a later step of this task; by him
        std::vector<size_t> ours, his;  // as this step left them; as neither of the two
        std::vector<Played> hisPlayed;
    };
    Now look() const
    {
        Now out;
        const std::vector<std::optional<Played>> live = host::played(part_->handle, notes_);
        for (size_t i = 0; i < notes_.size(); ++i) {
            if (!live[i]) {
                ++(part_->gone.count(notes_[i]) ? out.deleted : out.lost);
                continue;
            }
            const Played now = is_.scope.of(*live[i]);
            if (samePlayed(left_[i], before_[i])) continue;         // it was like that already
            ++out.found;
            if (samePlayed(now, before_[i])) ++out.old;
            else if (samePlayed(now, left_[i])) out.ours.push_back(i);
            else out.his.push_back(i), out.hisPlayed.push_back(now);
        }
        return out;
    }
    std::string mapNow() const
    {
        const std::optional<host::Part> p = host::readPart(part_->handle);
        return p ? host::mapOfTrack(p->track).value_or("") : "";
    }
    // Articulations are read by the map of the track: with another one they cannot be compared.
    bool otherMap() const { return is_.scope.marks && host::readPart(part_->handle) && mapNow() != map_; }

    const PlayedChange is_;
    const ThingRef part_;
    const HeardIn heard_;
    const std::shared_ptr<SongEdit> edit_;
    uint64_t visit_ = 0;                // the ids are from
    std::string map_;
    std::vector<uint64_t> notes_;
    std::vector<Played> before_, left_;     // one for one, only what is in the scope
    std::vector<size_t> going_;
    size_t stay_ = 0;
    std::optional<bool> there_ = true;      // as last seen
};

} // namespace

bool mapIsBack(const Thing& part, const std::string& map)
{
    const std::optional<std::string>& before = part.track->mapBefore;
    const std::optional<host::Part> p = before && *before != map ? host::readPart(part.handle) : std::nullopt;
    return p && host::mapOfTrack(p->track).value_or("") == *before;
}

Played PlayedScope::of(const Played& all) const
{
    Played out;
    if (curves)
        for (const host::ExpressionCurve& c : all.curves)
            if (!key || c.key == *key) out.curves.push_back(c);
    if (marks)
        for (const host::Mark& m : all.marks)
            if (group < 0 || m.group == group) out.marks.push_back(m);
    return out;
}

Played PlayedScope::with(Played all, const Played& mine) const
{
    if (curves) std::erase_if(all.curves, [&](const host::ExpressionCurve& c) { return !key || c.key == *key; });
    if (marks) std::erase_if(all.marks, [&](const host::Mark& m) { return group < 0 || m.group == group; });
    all.curves.insert(all.curves.end(), mine.curves.begin(), mine.curves.end());
    all.marks.insert(all.marks.end(), mine.marks.begin(), mine.marks.end());
    return all;
}

bool samePlayed(const Played& a, const Played& b)
{
    return a.curves.size() == b.curves.size() && a.marks.size() == b.marks.size() && std::fabs(a.release - b.release) < 2e-3 &&
           std::all_of(a.curves.begin(), a.curves.end(), [&](const host::ExpressionCurve& c) {
               return std::any_of(b.curves.begin(), b.curves.end(), [&](const host::ExpressionCurve& d) { return c.key == d.key && host::samePoints(c.points, d.points); });
           }) &&
           std::all_of(a.marks.begin(), a.marks.end(), [&](const host::Mark& m) { return std::find(b.marks.begin(), b.marks.end(), m) != b.marks.end(); });
}

std::vector<uint64_t> idsOf(const std::vector<host::Note>& notes)
{
    std::vector<uint64_t> ids;
    for (const host::Note& n : notes) ids.push_back(n.id);
    return ids;
}

bool claimPlayed(const Thing& part, const std::vector<host::Note>& notes, const PlayedScope& scope, TaskDraft& draft)
{
    const std::string of = "played " + std::to_string((uintptr_t)&part) + (scope.curves ? " curve " : " mark ");
    const std::string one = !scope.curves ? (scope.group < 0 ? "" : std::to_string(scope.group)) : scope.key ? std::to_string((int)scope.key->kind) + '/' + std::to_string(scope.key->number) : "";
    std::set<std::string> mine;                     // two notes on one place are one claim
    for (const host::Note& n : notes) mine.insert(of + placeKey(n) + ' ');
    for (const std::string& note : mine)
        if (draft.claimed(note + "all") || draft.claimed(note + (one.empty() ? "any" : one))) return false;
    for (const std::string& note : mine) {
        draft.claim(note + "any");
        draft.claim(note + (one.empty() ? "all" : one));
    }
    return true;
}

void notePlayed(Thing& part)
{
    part.wroteExpression = true;
    part.playedLeft.clear();
    const std::vector<uint64_t> ids = idsOf(host::notesOf(part.handle));
    const std::vector<std::optional<Played>> now = host::played(part.handle, ids);
    for (size_t i = 0; i < ids.size(); ++i)
        if (now[i]) part.playedLeft[ids[i]] = *now[i];
    part.heldLeft = rangesOf(part);
}

bool playedAsLeft(const Thing& part)
{
    const std::vector<uint64_t> ids = idsOf(host::notesOf(part.handle));
    const std::vector<std::optional<Played>> now = host::played(part.handle, ids);
    for (size_t i = 0; i < ids.size(); ++i) {
        const auto left = part.playedLeft.find(ids[i]);
        if (now[i] && !samePlayed(*now[i], left == part.playedLeft.end() ? Played() : left->second)) return false;
    }
    const auto held = rangesOf(part);
    return std::equal(held.begin(), held.end(), part.heldLeft.begin(), part.heldLeft.end(), [](const auto& a, const auto& b) {
        return a.first == b.first && std::equal(a.second.begin(), a.second.end(), b.second.begin(), b.second.end(),
                                                [](const host::Held& x, const host::Held& y) { return x.name == y.name && std::fabs(x.at - y.at) < 2e-3; });
    });
}

Words textOf(const std::vector<Played>& all, const std::function<Words(const Played&)>& text)
{
    std::vector<Words> different;
    for (const Played& p : all) {
        const Words t = text(p);
        if (std::none_of(different.begin(), different.end(), [&](const Words& d) { return d == t; })) different.push_back(t);
        if (different.size() > 1) return say("not all alike");
    }
    return different.empty() ? Words() : different[0];
}

std::unique_ptr<edit::Step> playedStep(PlayedChange change, std::shared_ptr<SongEdit> edit) { return std::make_unique<PlayedStep>(std::move(change), std::move(edit)); }

} // namespace cunductor::requests
