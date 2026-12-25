// {"kind":"notes.change","part":"m-..","from_bar":5,"to_bar":8,"transpose":12,"grid":"1/16"}: which notes, and what happens to them
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "cunductor/counted.h"
#include "cunductor/texts.h"
#include "cunductor/song_part.h"
#include "heard_in.h"
#include "list.h"
#include "names.h"
#include "note_rule.h"
#include "outside.h"

namespace cunductor::requests {
namespace {

Words notes(size_t n) { return plural((int64_t)n, say("note")); }

bool sameIn(const host::Note& a, const host::Note& b, unsigned fields)
{
    const auto near = [](double x, double y) { return std::fabs(x - y) < host::kSamePlace; };
    return (!(fields & host::kPitch) || a.pitch == b.pitch) && (!(fields & host::kVelocity) || a.velocity == b.velocity) && (!(fields & host::kChannel) || a.channel == b.channel) &&
           (!(fields & host::kStart) || near(a.start, b.start)) && (!(fields & host::kLength) || near(a.length, b.length));
}

class NoteChange final : public edit::Step {
public:
    NoteChange(ThingRef part, NoteWhich which, NoteRule rule, HeardIn heard, edit::Description shown, std::vector<host::Bar> bars, std::shared_ptr<SongEdit> edit)
        : part_(std::move(part)), which_(std::move(which)), rule_(std::move(rule)), heard_(std::move(heard)), shown_(std::move(shown)), bars_(std::move(bars)), edit_(std::move(edit)) {}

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
        host::Bars bars;
        const std::optional<host::Song> song = host::readSong();
        if (!song) return { edit::Progress::Status::Nothing, say("the notes cannot be changed now") };
        std::vector<host::Note> now = which_.of(host::notesOf(part_->handle), part_->start, part_->end);
        if ((int32_t)now.size() != shown_.count) return { edit::Progress::Status::Nothing, say("there are other notes in the part than when this was shown") };
        before_ = now;
        if (const Words why = rule_.apply(now, part_->start, part_->end, song->length, bars); !why.empty()) return { edit::Progress::Status::Nothing, why };
        const host::Outcome o = host::changeNotes(part_->handle, now, rule_.fields());
        if (!o.ok) return progressOf(o);
        after_ = std::move(now);
        for (std::vector<host::Note>* list : { &before_, &after_ })
            for (host::Note& n : *list) n.start -= part_->start;
        for (const host::Note& n : before_) part_->before.try_emplace(n.id, n);
        remember(after_);
        notePlaces(*part_, part_->start);
        visit_ = part_->visit;
        *wrote_ = true;
        return progressOf(o);
    }
    std::shared_ptr<const bool> wrote() const { return wrote_; }
    // That Cubase kept every value was looked at in the write itself: a later step of this task may have changed them again.
    std::optional<edit::Reading> readBack() override
    {
        if (atHand(*part_) && host::readPart(part_->handle)) return edit::Reading{ edit::Result::Applied, std::nullopt, {} };
        return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("{0} is not in the project any more", say("the part")) };
    }

    void undone() override { there_ = false; }
    std::optional<bool> there() override
    {
        if (!atHand(*part_) || visit_ != part_->visit) return there_;
        const Now now = look();
        if (now.deleted && !now.found) return there_;       // a later step of this task has deleted all of them: they say nothing
        return there_ = now.found && (there_ == false ? !now.ours.empty() : now.old < now.found);      // once back, what comes after is not ours
    }

    edit::Check checkPutBack(bool over) override
    {
        if (there() == false) return nothingThere();
        if (!atHand(*part_)) return refuses(whyNotAtHand(*part_, say("the part")));
        if (visit_ != part_->visit) return refuses(notFoundAgain(say("the notes")));
        const std::optional<host::Part> p = host::readPart(part_->handle);
        if (!p) return refuses(say("{0} is not in the project any more", say("the part")));
        if (p->locked) return refuses(say("{0} is locked in Cubase", say("the part")));
        const Now now = look();
        // Deleted by a later step of this task: putting that one back writes them as they were before the task.
        if (now.deleted && !now.found) return nothingThere();
        Since since;
        if (now.ours.empty()) since.was(say("the notes were changed"));
        since.add(heard_.putBack(*part_, say("would be changed too")));
        going_ = now.ours;
        if (over) {
            for (const host::Note& n : now.his) going_.push_back(n.id);
            std::sort(going_.begin(), going_.end());
        }
        stay_ = over ? 0 : (size_t)std::count_if(before_.begin(), before_.end(), [&](const host::Note& n) { return !part_->gone.count(n.id); }) - going_.size();
        edit::Check c = since.check(over);
        if (c.verdict == edit::Check::Verdict::Go && stay_) c.detail = stay_ == 1 ? say("{0} was changed or deleted since and stays", notes(stay_)) : say("{0} were changed or deleted since and stay", notes(stay_));
        if (now.his.empty()) return c;
        host::Bars bars;
        return withHis(std::move(c), { wordsFor(now.his, rule_.fields(), bars), {} }, [list = now.his] {
            host::Bars around;
            return notesRecord(list, around);
        });
    }
    edit::Progress putBack() override
    {
        std::vector<host::Note> back = thatWent(before_);
        remember(back);
        const std::optional<host::Part> p = host::readPart(part_->handle);
        if (!p) return { edit::Progress::Status::Nothing, say("{0} is not in the project any more", say("the part")) };
        const double start = startNow(*part_, *p);
        for (host::Note& n : back) n.start += start;
        const host::Outcome o = host::changeNotes(part_->handle, back, rule_.fields());
        notePlaces(*part_, start);
        return progressOf(o);
    }
    void putBackUndone(bool undone) override { remember(thatWent(undone ? after_ : before_)); }
    std::optional<edit::Reading> readPutBack() override
    {
        // With the earlier steps of this task put back too: those say what a note is like now, or have deleted it.
        const std::optional<host::Part> p = host::readPart(part_->handle);
        const double start = p ? startNow(*part_, *p) : 0;
        const std::vector<host::Note> now = host::notesOf(part_->handle);
        const bool went = std::none_of(now.begin(), now.end(), [&](host::Note n) {
            if (!std::binary_search(going_.begin(), going_.end(), n.id)) return false;
            n.start -= start;
            return !sameIn(n, part_->left.at(n.id), rule_.fields());
        });
        return edit::Reading{ !went ? edit::Result::NotConfirmed : stay_ ? edit::Result::Partly : edit::Result::Applied, std::nullopt, {} };
    }

private:
    struct Now {
        size_t found = 0, old = 0;      // of our notes; as they were before
        size_t deleted = 0;             // ... that this task has deleted since
        std::vector<uint64_t> ours;     // as this task left them, sorted
        std::vector<host::Note> his;    // of those this task had changed: as neither of the two, where they are in the project
    };
    Now look() const
    {
        Now out;
        const std::optional<host::Part> p = host::readPart(part_->handle);
        if (!p) return out;
        const double start = startNow(*part_, *p);
        std::map<uint64_t, host::Note> live;
        for (host::Note n : host::notesOf(part_->handle)) {
            n.start -= start;
            live[n.id] = n;
        }
        for (size_t i = 0; i < before_.size(); ++i) {
            const auto n = live.find(before_[i].id);
            if (n == live.end()) {
                out.deleted += part_->gone.count(before_[i].id);
                continue;
            }
            const auto left = part_->left.find(n->first);
            const bool changes = !sameIn(after_[i], before_[i], rule_.fields());     // one that was on the grid already does not
            out.found += changes;
            if (changes && sameIn(n->second, before_[i], rule_.fields())) ++out.old;
            else if (sameIn(n->second, left == part_->left.end() ? after_[i] : left->second, rule_.fields())) out.ours.push_back(n->first);
            else if (changes) {
                out.his.push_back(n->second);
                out.his.back().start += start;
            }
        }
        std::sort(out.ours.begin(), out.ours.end());
        return out;
    }
    std::vector<host::Note> thatWent(const std::vector<host::Note>& list) const
    {
        std::vector<host::Note> out;
        for (const host::Note& n : list)
            if (std::binary_search(going_.begin(), going_.end(), n.id)) out.push_back(n);
        return out;
    }
    void remember(const std::vector<host::Note>& list)
    {
        for (const host::Note& n : list) {
            const auto [at, isNew] = part_->left.try_emplace(n.id, n);
            if (isNew) continue;
            const unsigned f = rule_.fields();
            if (f & host::kPitch) at->second.pitch = n.pitch;
            if (f & host::kVelocity) at->second.velocity = n.velocity;
            if (f & host::kChannel) at->second.channel = n.channel;
            if (f & host::kStart) at->second.start = n.start;
            if (f & host::kLength) at->second.length = n.length;
        }
    }

    const ThingRef part_;
    const NoteWhich which_;
    const NoteRule rule_;
    const HeardIn heard_;
    const edit::Description shown_;
    const std::vector<host::Bar> bars_;     // the first and the last with one of the notes
    const std::shared_ptr<SongEdit> edit_;
    uint64_t visit_ = 0;                    // the ids are from
    std::vector<host::Note> before_, after_;        // one for one, counted from the start of the part
    std::vector<uint64_t> going_;
    size_t stay_ = 0;
    std::optional<bool> there_ = true;      // as last seen
    const std::shared_ptr<bool> wrote_ = std::make_shared<bool>(false);
};

} // namespace

MadeStep notesChange(const Json& args, TaskDraft& draft)
{
    if (!draft.song()) return noStep("unavailable", "Notes cannot be changed here: " + host::arrangeMissing() + '.');
    const Meant part = partMeant(args["part"].str(), draft);
    if (!part.thing) return noStep(part.reason, part.why);
    Thing::Plan& plan = planOf(*part.thing);
    NoteWhich which;
    NoteRule rule;
    if (const std::string why = readWhich(args, plan.notes, draft.bars, which); !why.empty()) return noStep("bad_step", why + '.');
    if (const std::string why = readRule(args, draft.bars, rule); !why.empty()) return noStep("bad_step", why + '.');
    const std::vector<host::Note> old = which.of(plan.notes, plan.start, plan.end);
    if (old.empty()) return noStep("no_such_notes", "There is no such note in this part.");
    if (rule.start && old.size() > 1) return noStep("bad_step", "\"start\" is for a single note, and " + std::to_string(old.size()) + " are meant. Use \"later\" or \"grid\" for many.");
    std::vector<host::Note> now = old;
    if (const std::string why = rule.apply(now, plan.start, plan.end, draft.song()->length, draft.bars); !why.empty()) return noStep("out_of_range", why + '.');
    if (std::equal(old.begin(), old.end(), now.begin(), [&](const host::Note& a, const host::Note& b) { return sameIn(a, b, rule.fields()); }))
        return noStep("no_change", "Those notes are like that already.");

    size_t next = 0;
    for (host::Note& n : plan.notes)
        if (which.takes(n, plan.start, plan.end)) n = now[next++];
    std::stable_sort(plan.notes.begin(), plan.notes.end(), [](const host::Note& a, const host::Note& b) { return a.start < b.start; });

    edit::Description d;
    d.action = edit::Action::Change;
    d.noun = say("note");
    d.count = (int32_t)old.size();
    d.target = { part.thing->track->label, part.thing->label };
    d.title = say("Change {0} in {1} on {2}", old.size() == 1 ? Words(pitchName(old[0].pitch)) : notes(old.size()), part.thing->label, part.thing->track->label);
    d.old.text = wordsFor(old, rule.fields(), draft.bars);
    d.wanted.text = wordsFor(now, rule.fields(), draft.bars);
    const auto add = [&](const Words& more) { d.wanted.text = say(texts::kPair, d.wanted.text, more); };
    if (old.size() > 1 && rule.transpose) {
        const Words by = plural(std::abs(rule.transpose), say("semitone"));
        add(rule.transpose > 0 ? say("{0} higher", by) : say("{0} lower", by));
    }
    if (rule.grid > 0) add(say("on the {0} grid", rule.gridName));
    if (rule.randomStart > 0) add(say("a little off the beat at random"));
    if (rule.randomVelocity) add(say("at random by up to {0}", rule.randomVelocity));
    const HeardIn heard(*part.thing);
    d.warning = heard.warning(say("the change will be heard"));
    if (part.thing->made) d.needs = { part.thing->step };
    std::vector<host::Bar> bars;
    for (const host::Note* n : { &old.front(), &old.back() })
        if (const auto b = draft.bars.around(n->start)) bars.push_back(*b);
    draft.touches(part.thing);
    part.thing->rewritten = true;
    auto step = std::make_unique<NoteChange>(part.thing, which, rule, heard, std::move(d), std::move(bars), draft.edit());
    auto found = outsideNotes(part.thing, step->wrote());
    return { std::move(step), {}, {}, {}, {}, {}, {}, std::move(found) };
}

} // namespace cunductor::requests
