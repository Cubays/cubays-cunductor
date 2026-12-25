// {"kind":"notes.delete","part":"m-..","highest":35}: the notes that all of it fits
#include <algorithm>
#include <set>

#include "cunductor/counted.h"
#include "cunductor/texts.h"
#include "cunductor/song_part.h"
#include "heard_in.h"
#include "how_played.h"
#include "list.h"
#include "names.h"
#include "note_rule.h"
#include "outside.h"
#include "remake.h"

namespace cunductor::requests {
namespace {

Words notes(size_t n) { return plural((int64_t)n, say("note")); }

class NotesGone final : public edit::Step {
public:
    NotesGone(ThingRef part, NoteWhich which, HeardIn heard, edit::Description shown, std::vector<host::Bar> bars, std::shared_ptr<SongEdit> edit)
        : part_(std::move(part)), which_(std::move(which)), heard_(std::move(heard)), shown_(std::move(shown)), bars_(std::move(bars)), edit_(std::move(edit)) {}

    edit::Description describe() const override { return shown_; }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }

    edit::Check check() override
    {
        if (const edit::Check c = ready(*part_, *edit_); c.verdict != edit::Check::Verdict::Go) return c;
        if (const Words other = otherBars(bars_); !other.empty()) return changed(other);
        return heard_.asShown(*part_, *edit_) ? goes() : changed(otherCopies());
    }
    edit::Progress write() override
    {
        notes_ = which_.of(host::notesOf(part_->handle), part_->start, part_->end);
        if ((int32_t)notes_.size() != shown_.count) return { edit::Progress::Status::Nothing, say("there are other notes in the part than when this was shown") };
        std::vector<uint64_t> ids;
        for (host::Note& n : notes_) {
            ids.push_back(n.id);
            n.start -= part_->start;
        }
        played_ = host::played(part_->handle, ids);
        const host::Outcome o = host::deleteNotes(part_->handle, ids);
        if (o.ok) part_->gone.insert(ids.begin(), ids.end());
        notePlaces(*part_, part_->start);
        onlyOurs_ = std::all_of(ids.begin(), ids.end(), [&](uint64_t id) { return part_->ours.count(id) != 0; });
        visit_ = part_->visit;
        *wrote_ = o.ok;
        return progressOf(o);
    }
    std::shared_ptr<const bool> wrote() const { return wrote_; }
    std::optional<edit::Reading> readBack() override
    {
        return edit::Reading{ there() == true ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt, {} };
    }

    void undone() override { there_ = false; }
    std::optional<bool> there() override
    {
        if (!part_->remakes.empty() && visit_ == part_->visit && !part_->remakes.back()->look()) return there_ = false;      // his Undo took the part itself
        if (onlyOurs_ || !atHand(*part_) || visit_ != part_->visit || !host::readPart(part_->handle)) return there_;
        return there_ = !missing().empty();
    }

    edit::Check checkPutBack(bool over) override
    {
        anew_ = false;
        outside_ = 0;
        if (there() == false) return nothingThere();
        if (!atHand(*part_)) return refuses(whyNotAtHand(*part_, say("the part")));
        if (visit_ != part_->visit) return refuses(notFoundAgain(say("the notes")));
        const std::optional<host::Part> p = host::readPart(part_->handle);
        if (!p) return refuses(say("{0} is not in the project any more", say("the part")));
        if (p->locked) return refuses(say("{0} is locked in Cubase", say("the part")));
        Since since;
        since.add(heard_.putBack(*part_, say("would get the notes too")));
        return since.check(over);
    }
    // Before the start of the project nothing can be written.
    Words onlyByUndo() override
    {
        const std::vector<size_t> which = missing();
        const std::optional<host::Part> p = host::readPart(part_->handle);
        const bool some = which.empty() || (p && std::any_of(which.begin(), which.end(), [&](size_t i) { return fits(asBefore(i), startNow(*part_, *p)); }));
        return some ? Words() : shorter("the notes would lie before the start of the project now, and only Cubase's own Undo brings them back", say("the notes would lie before the start of the project now"));
    }
    // Where Cubase's own Undo cannot do it any more: written anew, as they were before the task. Those the task itself had written
    // are not: the step that wrote them is put back too.
    edit::Progress putBack() override
    {
        const std::optional<host::Part> p = host::readPart(part_->handle);
        if (!p) return { edit::Progress::Status::Nothing, say("{0} is not in the project any more", say("the part")) };
        const double start = startNow(*part_, *p);
        std::vector<size_t> which = missing();
        outside_ = std::erase_if(which, [&](size_t i) { return !fits(asBefore(i), start); });
        if (which.empty()) return progressOf({ true });
        std::vector<host::Note> again;
        for (size_t i : which) {
            again.push_back(asBefore(i));
            again.back().start += start;
        }
        host::Outcome o = host::addNotes(part_->handle, again);
        if (o.ok && host::expressionMissing().empty()) o = host::playLike(part_->handle, idsOf(again), playedBefore(which));
        anew_ = o.ok;
        notePlaces(*part_, start);
        return progressOf(o);
    }
    void putBackUndone(bool undone) override
    {
        if (onlyOurs_) there_ = undone;
    }
    std::optional<edit::Reading> readPutBack() override
    {
        if (onlyOurs_) there_ = false;
        if (outside_) return edit::Reading{ edit::Result::Partly, std::nullopt, say("{0} would lie before the start of the project and cannot be written again", notes(outside_)) };
        return edit::Reading{ there() == false ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt,
                              !anew_ ? Words() : host::expressionMissing().empty() ? say("written anew, without mute and selection") : say("written anew, without mute, selection and note expression") };
    }

private:
    const host::Note& asBefore(size_t i) const
    {
        const auto before = part_->before.find(notes_[i].id);
        return before == part_->before.end() ? notes_[i] : before->second;
    }
    // How they were played before the task; an articulation only while the map of the track still has it.
    std::vector<host::Played> playedBefore(const std::vector<size_t>& which) const
    {
        const std::optional<host::Part> p = host::readPart(part_->handle);
        const std::optional<std::string> map = p ? host::mapOfTrack(p->track) : std::nullopt;
        const std::vector<host::Articulation> has = map ? host::articulationsOf(*map) : std::vector<host::Articulation>();
        std::vector<host::Played> out;
        for (const size_t i : which) {
            const auto before = part_->playedBefore.find(notes_[i].id);
            out.push_back(before != part_->playedBefore.end() ? before->second : played_[i].value_or(host::Played()));
            std::erase_if(out.back().marks, [&](const host::Mark& m) { return std::none_of(has.begin(), has.end(), [&](const host::Articulation& a) { return !a.direction && a.mark == m; }); });
        }
        return out;
    }
    static bool fits(const host::Note& n, double start) { return start + n.start > -host::kSamePlace; }
    // Of notes_, by their places: those that are not in the part. Without those the task had written.
    std::vector<size_t> missing() const
    {
        std::set<uint64_t> live;
        for (const host::Note& x : host::notesOf(part_->handle)) live.insert(x.id);
        std::vector<size_t> out;
        for (size_t i = 0; i < notes_.size(); ++i)
            if (!live.count(notes_[i].id) && !part_->ours.count(notes_[i].id)) out.push_back(i);
        return out;
    }

    const ThingRef part_;
    const NoteWhich which_;
    const HeardIn heard_;
    const edit::Description shown_;
    const std::vector<host::Bar> bars_;
    const std::shared_ptr<SongEdit> edit_;
    std::vector<host::Note> notes_;         // counted from the start of the part
    std::vector<std::optional<host::Played>> played_;       // one for one
    uint64_t visit_ = 0;                    // their ids are from
    size_t outside_ = 0;                    // so many could not be written
    bool anew_ = false;                     // ... by the put back that is being read
    const std::shared_ptr<bool> wrote_ = std::make_shared<bool>(false);
    bool onlyOurs_ = false;                 // the task had written all of them itself: whether they are gone says nothing
    std::optional<bool> there_ = true;      // the deletion, as last seen
};

} // namespace

MadeStep notesDelete(const Json& args, TaskDraft& draft)
{
    if (!draft.song()) return noStep("unavailable", "Notes cannot be deleted here: " + host::arrangeMissing() + '.');
    const Meant part = partMeant(args["part"].str(), draft);
    if (!part.thing) return noStep(part.reason, part.why);
    Thing::Plan& plan = planOf(*part.thing);
    NoteWhich which;
    if (const std::string why = readWhich(args, plan.notes, draft.bars, which); !why.empty()) return noStep("bad_step", why + '.');
    const std::vector<host::Note> old = which.of(plan.notes, plan.start, plan.end);
    if (old.empty()) return noStep("no_such_notes", "There is no such note in this part.");
    const bool all = (ptrdiff_t)old.size() == std::count_if(plan.notes.begin(), plan.notes.end(), [&](const host::Note& n) { return inPart(n, plan.start, plan.end); });
    std::erase_if(plan.notes, [&](const host::Note& n) { return which.takes(n, plan.start, plan.end); });

    edit::Description d;
    d.action = edit::Action::Delete;
    d.replaces = true;
    d.noun = say("note");
    d.count = (int32_t)old.size();
    d.target = { part.thing->track->label, part.thing->label };
    d.title = all && old.size() > 1 ? say("Delete all {0} in {1} on {2}", notes(old.size()), part.thing->label, part.thing->track->label)
                                    : say("Delete {0} in {1} on {2}", old.size() == 1 ? Words(pitchName(old[0].pitch)) : notes(old.size()), part.thing->label, part.thing->track->label);
    d.old.text = wordsFor(old, host::kPitch | host::kStart, draft.bars);
    d.note = say("Put back is exact only as the newest change");
    const HeardIn heard(*part.thing);
    d.warning = heard.warning(say("the notes will be gone"));
    if (part.thing->made) d.needs = { part.thing->step };
    std::vector<host::Bar> bars;
    for (const host::Note* n : { &old.front(), &old.back() })
        if (const auto b = draft.bars.around(n->start)) bars.push_back(*b);
    draft.touches(part.thing);
    part.thing->rewritten = true;
    auto step = std::make_unique<NotesGone>(part.thing, which, heard, std::move(d), std::move(bars), draft.edit());
    auto found = outsideNotes(part.thing, step->wrote());
    return { std::move(step), {}, {}, {}, {}, {}, {}, std::move(found) };
}

} // namespace cunductor::requests
