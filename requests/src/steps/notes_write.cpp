// {"kind":"notes.write","part":"$line","notes":[[36,17,1,0.5,100],..]}: [pitch, bar, beat, length in beats, velocity]
#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include "cunductor/counted.h"
#include "cunductor/texts.h"
#include "cunductor/song_part.h"
#include "cunductor/expression.h"
#include "cunductor/unseen.h"
#include "heard_in.h"
#include "list.h"
#include "names.h"
#include "note_rule.h"
#include "outside.h"

namespace cunductor::requests {
namespace {

constexpr size_t kMaxNotes = 2000;      // in one task: what still fits into one request
constexpr double kShortest = 1.0 / 480; // Cubase's tick

bool samePlace(double a, double b) { return std::fabs(a - b) < host::kSamePlace; }
bool same(const host::Note& a, const host::Note& b)
{
    return samePlace(a.start, b.start) && samePlace(a.length, b.length) && a.pitch == b.pitch && a.velocity == b.velocity && a.channel == b.channel && a.muted == b.muted;
}
Words notes(size_t n) { return plural((int64_t)n, say("note")); }

class NewNotes final : public edit::Step {
public:
    NewNotes(ThingRef part, std::vector<host::Note> list, std::vector<host::Bar> used, Words bars, Words range, std::shared_ptr<SongEdit> edit)
        : part_(std::move(part)), notes_(std::move(list)), used_(std::move(used)), heard_(*part_), bars_(std::move(bars)), range_(std::move(range)), edit_(std::move(edit)) {}

    edit::Description describe() const override
    {
        edit::Description d;
        d.action = edit::Action::Create;
        d.noun = say("note");
        d.count = (int32_t)notes_.size();
        d.target = { part_->track->label, part_->label };
        d.title = say("Notes in {0} on {1}", part_->label, part_->track->label);
        d.wanted.text = say(texts::kPair, bars_, range_);
        d.brief = bars_;
        d.warning = heard_.warning(say("the notes will be heard"));
        if (part_->made) d.needs = { part_->step };
        return d;
    }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }
    bool writesAgain() const override { return true; }

    edit::Check check() override
    {
        if (const Words why = edit_->cannot(); !why.empty()) return refuses(why);
        if (const Words other = otherBars(used_); !other.empty()) return changed(other);
        if (!part_->handle) return later();
        if (!atHand(*part_)) return changed(notFoundAgain(say("the part \"{0}\"", part_->name)));
        const std::optional<host::Part> p = host::readPart(part_->handle);
        if (!p) return refuses(say("{0} is not in the project any more", say("the part")));
        if (p->locked) return refuses(say("{0} is locked in Cubase", say("the part")));
        if (part_->made) return goes();
        if (p->track != part_->track->handle) return changed(say("{0} is on another track now", say("the part")));
        if (const Words other = otherTrack(*part_->track); !other.empty()) return changed(other);
        if (p->name != part_->name) return changed(say("{0} is called \"{1}\" now", say("the part \"{0}\"", part_->name), p->name));
        if (!samePlace(p->start, part_->start) || !samePlace(p->end, part_->end)) return changed(say("{0} was moved or resized", say("the part")));
        return heard_.asShown(*part_, *edit_) ? goes() : changed(otherCopies());
    }
    edit::Progress write() override
    {
        for (host::Note& n : notes_) part_->ours.erase(std::exchange(n.id, 0));      // of a write before
        const host::Outcome o = host::addNotes(part_->handle, notes_);
        if (!o.ok) return { edit::Progress::Status::Nothing, o.why };
        for (const host::Note& n : notes_) part_->ours.insert(n.id);
        visit_ = part_->visit;
        from_ = part_->start;
        *wrote_ = true;
        return { edit::Progress::Status::Done, {} };
    }
    std::shared_ptr<const bool> wrote() const { return wrote_; }
    std::optional<edit::Reading> readBack() override
    {
        if (!atHand(*part_)) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, notFoundAgain(say("the part")) };
        const Seen s = look();
        expression_ = host::expressionNotes(part_->handle);
        articulated_ = host::articulatedNotes(part_->handle);
        if (s.same.size() + s.taken == notes_.size()) return edit::Reading{ edit::Result::Applied, std::nullopt, {} };
        const size_t there = s.same.size() + s.changed.size();
        return edit::Reading{ there ? edit::Result::Partly : edit::Result::NotConfirmed, std::nullopt,
                              say("only {0} of {1} can be read back as written", s.same.size(), notes(notes_.size())) };
    }

    void undone() override { there_ = false; }
    std::optional<bool> there() override
    {
        if (!atHand(*part_)) return there_;
        const std::optional<host::Part> p = host::readPart(part_->handle);
        if (!p) {
            counted_ = -1;
            return there_ = false;
        }
        if (visit_ != part_->visit || p->notes != counted_) {       // his own notes count too
            const Seen s = look();
            counted_ = p->notes;
            if (!s.same.empty() || !s.changed.empty() || !s.lost) there_ = !s.same.empty() || !s.changed.empty();
        }
        return there_;
    }

    edit::Check checkPutBack(bool over) override
    {
        if (!atHand(*part_)) return there_ ? refuses(whyNotAtHand(*part_, say("the part"))) : nothingThere();
        const std::optional<host::Part> p = host::readPart(part_->handle);
        const Seen s = p ? look() : Seen();
        if (s.same.empty() && s.changed.empty()) return s.lost && there_ ? refuses(notFoundAgain(say("the notes"))) : nothingThere();
        if (p->locked) return refuses(say("{0} is locked in Cubase", say("the part")));
        Since since;
        if (s.same.empty()) since.was(say("the notes were changed"));
        since.add(heard_.putBack(*part_, say("would lose the notes too")));
        // A note does not show it, only how many in the part have some.
        const std::optional<int> now = host::expressionNotes(part_->handle);
        if (now && expression_ && *now > *expression_) since.was(say("there is more note expression in the part than before, and the notes would take theirs along"));
        const std::optional<int> marks = host::articulatedNotes(part_->handle);
        if (marks && articulated_ && *marks > *articulated_) since.was(say("there are more articulations in the part than before, and the notes would take theirs along"));
        told_ = over || (now && expression_);
        going_ = s.same;
        const size_t changed = over ? 0 : s.changed.size();
        if (over)
            for (const host::Note& n : s.changed) going_.push_back(n.id);
        stay_ = changed + s.lost;
        edit::Check c = since.check(over);
        if (c.verdict == edit::Check::Verdict::Go) {
            if (changed) c.detail = leftAlone(notes(changed), changed);
            if (s.lost) c.detail = c.detail.empty() ? notFoundAgain(notes(s.lost)) : say(texts::kPair, c.detail, notFoundAgain(notes(s.lost)));
        }
        if (s.changed.empty()) return c;
        host::Bars bars;
        return withHis(std::move(c), { wordsFor(s.changed, kEveryField & ~host::kChannel, bars), {} }, [list = s.changed] {
            host::Bars around;
            return notesRecord(list, around);
        });
    }
    Words onlyByUndo() override { return told_ ? Words() : say("it cannot be read whether the notes were given note expression since"); }
    edit::Progress putBack() override
    {
        const host::Outcome o = host::deleteNotes(part_->handle, going_);
        return { o.ok ? edit::Progress::Status::Done : edit::Progress::Status::Nothing, o.why };
    }
    std::optional<edit::Reading> readPutBack() override
    {
        if (!atHand(*part_)) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, notFoundAgain(say("the part")) };
        counted_ = -1;
        const Seen s = look();
        const bool gone = s.same.empty();
        return edit::Reading{ !gone ? edit::Result::NotConfirmed : stay_ ? edit::Result::Partly : edit::Result::Applied, std::nullopt, {} };
    }

private:
    struct Seen {
        std::vector<uint64_t> same;     // as written
        std::vector<host::Note> changed;    // there, but not as written: as they are now
        size_t lost = 0;                // not told from others after the project was away: there or not
        size_t taken = 0;               // deleted by a later step of this task
    };
    // After the project was away the notes go by other ids. Where more of them read like ours than we wrote, none is taken for ours.
    void findAgain(const std::vector<host::Note>& now)
    {
        if (visit_ != part_->visit)
            for (host::Note& n : notes_) n.id = 0;
        visit_ = part_->visit;
        for (host::Note& mine : notes_) {
            if (mine.id) continue;
            std::vector<uint64_t> like;
            for (const host::Note& n : now)
                if (same(n, mine) && !part_->ours.count(n.id)) like.push_back(n.id);
            if (like.empty() || like.size() > (size_t)std::count_if(notes_.begin(), notes_.end(), [&](const host::Note& n) { return !n.id && same(n, mine); })) continue;
            part_->ours.insert(mine.id = like[0]);
        }
    }
    Seen look()
    {
        const std::vector<host::Note> now = host::notesOf(part_->handle);
        findAgain(now);
        std::map<uint64_t, const host::Note*> ours;
        Seen s;
        // A later step of this task may have moved the part, or changed a note that is ours.
        for (host::Note& n : notes_) n.start += part_->start - from_;
        from_ = part_->start;
        for (host::Note& n : notes_)
            if (const auto left = part_->left.find(n.id); n.id && left != part_->left.end()) {
                n = left->second;
                n.start += part_->start;
            }
        for (const host::Note& n : notes_) {
            if (part_->gone.count(n.id)) ++s.taken;
            else if (n.id) ours[n.id] = &n;
            else ++s.lost;
        }
        for (const host::Note& n : now) {
            const auto mine = ours.find(n.id);
            if (mine == ours.end()) continue;
            if (same(n, *mine->second)) s.same.push_back(n.id);
            else s.changed.push_back(n);
        }
        return s;
    }

    const ThingRef part_;
    std::vector<host::Note> notes_;
    const std::vector<host::Bar> used_;     // the bars he reads, and all that have notes
    const HeardIn heard_;
    const Words bars_, range_;
    const std::shared_ptr<SongEdit> edit_;
    uint64_t visit_ = 0;                // the ids of notes_ are from
    double from_ = 0;                   // their places count with the part here
    std::vector<uint64_t> going_;
    size_t stay_ = 0;
    std::optional<int> expression_, articulated_;       // host::expressionNotes and articulatedNotes as this task has left the part
    bool told_ = false;                 // ... and then and now it could be read
    int counted_ = -1;
    bool there_ = true;
    const std::shared_ptr<bool> wrote_ = std::make_shared<bool>(false);
};

// "" = `out` is the note.
std::string readNote(const Json& j, int channel, double projectEnd, host::Bars& bars, host::Note& out, int& bar)
{
    const std::vector<Json>& v = j.items();
    if (v.size() != 5 || !v[0].isInt() || !v[1].isInt() || !v[2].isNumber() || !v[3].isNumber() || !v[4].isInt())
        return "is not [pitch, bar, beat, length in beats, velocity] with whole numbers for pitch, bar and velocity";
    const int64_t pitch = v[0].intOr(-1), number = v[1].intOr(0), velocity = v[4].intOr(0);
    const double beat = v[2].numberOr(0), length = v[3].numberOr(0);
    if (pitch < 0 || pitch > 127) return "has pitch " + v[0].dump() + "; pitches go from 0 to 127, 60 is C3";
    if (velocity < 1 || velocity > 127) return "has velocity " + v[4].dump() + "; it goes from 1 to 127";
    const std::optional<host::Bar> b = number > -100000 && number < 100000 ? bars.number((int)number) : std::nullopt;
    if (!b) return "is in bar " + v[1].dump() + ", which this project does not have";
    if (!std::isfinite(beat) || !b->has(beat)) return "is on beat " + v[2].dump() + "; bar " + std::to_string(number) + " is in " + std::to_string(b->beats) + '/' + std::to_string(b->unit) + ", its first beat is 1";
    out = { 0, b->at(beat), length * 4 / b->unit, (int)pitch, (int)velocity, channel, false };
    if (!(out.length >= kShortest - 1e-9)) return "has length " + v[3].dump() + "; the shortest is " + std::to_string(kShortest * b->unit / 4).substr(0, 6) + " beats";
    if (out.start + out.length > projectEnd + host::kSamePlace) return "ends after the project does";
    bar = (int)number;
    return {};
}

} // namespace

MadeStep notesWrite(const Json& args, TaskDraft& draft)
{
    const std::string& in = args["part"].str();
    const Json& list = args["notes"];
    const int64_t channel = args["channel"].isNull() ? 1 : args["channel"].intOr(0);
    if (in.empty() || !list.isArray() || list.items().empty()) return noStep("bad_step", "It needs \"part\" and \"notes\" with at least one note.");
    if (channel < 1 || channel > 16) return noStep("bad_step", "\"channel\" goes from 1 to 16.");
    if (!draft.song()) return noStep("unavailable", "Notes cannot be written here: " + host::arrangeMissing() + '.');
    draft.notes += list.items().size();
    if (draft.notes > kMaxNotes) return noStep("too_many_notes", "A task writes at most " + std::to_string(kMaxNotes) + " notes. Leave the rest to a second task.");
    const Meant part = partMeant(in, draft);
    if (!part.thing) return noStep(part.reason, part.why);

    std::vector<host::Note> notes(list.items().size());
    Thing::Plan& plan = planOf(*part.thing);
    std::map<int, host::Bar> used;
    int first = INT32_MAX, last = INT32_MIN, low = 127, high = 0;
    for (size_t i = 0; i < notes.size(); ++i) {
        int bar = 0;
        if (const std::string why = readNote(list.items()[i], (int)channel - 1, draft.song()->length, draft.bars, notes[i], bar); !why.empty())
            return noStep("bad_note", "Note " + std::to_string(i + 1) + ' ' + why + '.');
        used[bar] = *draft.bars.number(bar);
        first = std::min(first, bar);
        last = std::max(last, bar);
        low = std::min(low, notes[i].pitch);
        high = std::max(high, notes[i].pitch);
    }
    plan.notes.insert(plan.notes.end(), notes.begin(), notes.end());
    std::stable_sort(plan.notes.begin(), plan.notes.end(), [](const host::Note& a, const host::Note& b) { return a.start < b.start; });
    const Words range = low == high ? Words(pitchName(low)) : say("{0} to {1}", pitchName(low), pitchName(high));
    std::vector<host::Bar> bars;
    for (const auto& [number, bar] : used) bars.push_back(bar);
    draft.touches(part.thing);
    part.thing->rewritten = true;
    auto step = std::make_unique<NewNotes>(part.thing, std::move(notes), std::move(bars), barRange(first, last), range, draft.edit());
    auto found = outsideNotes(part.thing, step->wrote());
    return { std::move(step), {}, {}, {}, {}, {}, {}, std::move(found) };
}

} // namespace cunductor::requests
