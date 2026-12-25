// {"kind":"part.split","part":"m-..","bar":9,"beat":1,"as":"$tail"}: "part" goes on as the first half, "as" is the second one
// {"kind":"part.glue","parts":["m-..","m-.."],"as":"$verse"}: the first from the left goes on as the whole
#include <algorithm>
#include <cmath>

#include "cunductor/counted.h"
#include "cunductor/host.h"
#include "cunductor/song_part.h"
#include "cunductor/texts.h"
#include "event_thing.h"
#include "list.h"
#include "names.h"
#include "new_part.h"
#include "remake.h"

namespace cunductor::requests {
namespace {

constexpr size_t kMostParts = 64;
constexpr double kTick = 1.0 / 480;

struct Pieces {
    std::vector<ThingRef> from;                 // what goes: they are other parts afterwards
    std::vector<ThingRef> made;                 // what is there then, from the left
    std::function<host::Outcome()> make;        // sets the handles
    edit::Description shown;
    std::vector<host::Bar> bars;
};

class PiecesStep final : public edit::Step {
public:
    PiecesStep(Pieces what, std::shared_ptr<Remake> remake, std::shared_ptr<SongEdit> edit) : what_(std::move(what)), remake_(std::move(remake)), edit_(std::move(edit)) {}

    edit::Description describe() const override { return what_.shown; }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }
    Words onlyByUndo() override { return edit::undoBringsItBack(); }

    edit::Check check() override
    {
        if (const Words other = otherBars(what_.bars); !other.empty()) return changed(other);
        for (const ThingRef& p : what_.from)
            if (const edit::Check c = ready(*p, *edit_); c.verdict != edit::Check::Verdict::Go) return c;
        return goes();
    }
    edit::Progress write() override
    {
        remake_->begin(what_.from);
        return progressOf(what_.make());
    }
    std::optional<edit::Reading> readBack() override
    {
        const auto same = [](double a, double b) { return std::fabs(a - b) < host::kSamePlace; };
        for (const ThingRef& p : what_.made) {
            if (p->over) continue;
            const std::optional<host::Part> now = host::readPart(p->handle);
            if (!now) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("the new part is not in the project") };
            if (now->track != p->track->handle || !same(now->start, p->start) || !same(now->end, p->end)) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("the new part is not where it was meant to be") };
        }
        return edit::Reading{ edit::Result::Applied, std::nullopt, {} };
    }

    void undone() override { remake_->there = false; }
    std::optional<bool> there() override { return remake_->look(); }
    edit::Check checkPutBack(bool) override
    {
        if (there() == false) return nothingThere();
        return remake_->visit == host::visit() ? goes() : refuses(say("{0} cannot be brought back since another project was active", say("the part")));
    }
    edit::Progress putBack() override { return { edit::Progress::Status::Nothing, edit::undoBringsItBack() }; }
    std::optional<edit::Reading> readPutBack() override { return edit::Reading{ there() == false ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt, {} }; }

private:
    const Pieces what_;
    const std::shared_ptr<Remake> remake_;
    const std::shared_ptr<SongEdit> edit_;
};

// Every earlier step on them rests under this one.
void needAll(edit::Description& d, const Thing& part, size_t step)
{
    if (part.made) need(d.needs, part.step);
    for (const size_t s : part.named)
        if (s < step) need(d.needs, s);
}

const char kAfterNotes[] = "An earlier step of this task writes or changes notes, their expression or controllers of this part: put this step before that one, or into a second task.";

std::vector<host::Note> clipped(const std::vector<host::Note>& all, double start, double end)
{
    std::vector<host::Note> out;
    for (host::Note n : all) {
        const double to = std::min(n.start + n.length, end), from = std::max(n.start, start);
        if (to - from < kTick / 2) continue;
        n.id = 0;
        n.start = from, n.length = to - from;
        out.push_back(n);
    }
    return out;
}

Json notesIn(const Thing& part)
{
    const std::optional<host::Part> now = host::readPart(part.handle);
    return now ? Json(now->notes) : Json();
}
// Once it is undone: the parts from before, by the ids the client had for them.
Json back(const Remake& r)
{
    Json ids = Json::array();
    for (const uint64_t part : r.back()) ids.push(host::partId(part));
    return ids.items().empty() ? Json::object() : Json::object().set("parts", std::move(ids));
}

std::shared_ptr<Remake> remakeOf(const std::vector<ThingRef>& from, const std::vector<ThingRef>& made, TaskDraft& draft)
{
    const auto r = std::make_shared<Remake>();
    r->edit = draft.edit();
    for (const std::vector<ThingRef>* list : { &from, &made })
        for (const ThingRef& p : *list)
            if (p->remakes.empty() || p->remakes.back() != r) p->remakes.push_back(r);
    return r;
}

} // namespace

MadeStep partSplit(const Json& args, TaskDraft& draft)
{
    if (!draft.song()) return noStep("unavailable", "Parts cannot be split here: " + host::arrangeMissing() + '.');
    const Meant part = partMeant(args["part"].str(), draft);
    if (!part.thing) return noStep(part.reason, part.why);
    const ThingRef first = part.thing;
    if (first->rewritten) return noStep("wrong_order", kAfterNotes);
    double at = 0;
    if (const std::string why = readPlace(args["bar"], args["beat"].isNull() ? Json(1) : args["beat"], draft.bars, at); !why.empty()) return noStep("out_of_range", why + '.');
    Thing::Plan& plan = planOf(*first);
    if (at < plan.start + kTick || at > plan.end - kTick)
        return noStep("out_of_range", "It can only be split inside: it goes from " + placeText(plan.start, draft.bars) + " to " + placeText(plan.end, draft.bars) + '.');

    Pieces w;
    edit::Description& d = w.shown;
    d.noun = say("part");
    d.target = { first->track->label, first->label };
    d.title = say("Split part {0} on {1}", first->label, first->track->label);
    d.old.text = barsOf(plan.start, plan.end, draft.bars);
    d.wanted.text = say(texts::kPair, barsOf(plan.start, at, draft.bars), barsOf(at, plan.end, draft.bars));
    d.note = say("Put back only as the newest change");
    needAll(d, *first, draft.step);
    if (const auto bar = draft.bars.around(at)) w.bars.push_back(*bar);

    const ThingRef second = plannedPart(first->track, plan.name, at, plan.end, draft);
    second->cut = true;
    second->plan = Thing::Plan{ at, plan.end, plan.muted, clipped(plan.notes, at, plan.end), plan.name };
    plan.notes = clipped(plan.notes, plan.start, at);
    plan.end = at;
    if (std::string why = callIt(args["as"], second, draft); !why.empty()) return noStep("bad_name", std::move(why));
    for (const ThingRef& half : { first, second }) draft.touches(half);
    w.from = { first };
    w.made = { first, second };
    w.make = [first, second, at] {
        uint64_t before = 0, after = 0;
        const host::Outcome o = host::cutPart(first->handle, at, before, after);
        if (!o.ok) return o;
        first->handle = before, second->handle = after;
        second->visit = first->visit;
        second->end = first->end;
        first->end = at;
        second->name = first->name;
        return o;
    };
    const auto remake = remakeOf(w.from, w.made, draft);
    return { std::make_unique<PiecesStep>(std::move(w), remake, draft.edit()), {}, [second] { return atHand(*second) && host::readPart(second->handle) ? host::partId(second->handle) : std::string(); }, {}, {}, {}, {},
             [first, second, remake] {
                 if (!remake->look()) return back(*remake);
                 return Json::object().set("notes", notesIn(*second)).set("first", host::partId(first->handle)).set("first_notes", notesIn(*first));
             } };
}

MadeStep partGlue(const Json& args, TaskDraft& draft)
{
    if (!draft.song()) return noStep("unavailable", "Parts cannot be glued here: " + host::arrangeMissing() + '.');
    const std::vector<Json>& refs = args["parts"].items();
    if (refs.size() < 2 || refs.size() > kMostParts) return noStep("bad_step", "\"parts\" are 2 to " + std::to_string(kMostParts) + " parts of one track.");
    std::vector<ThingRef> all;
    for (const Json& ref : refs) {
        const Meant part = partMeant(ref.str(), draft);
        if (!part.thing) return noStep(part.reason, part.why);
        if (std::find(all.begin(), all.end(), part.thing) != all.end()) return noStep("bad_step", "\"parts\" names the same part twice.");
        if (part.thing->rewritten) return noStep("wrong_order", kAfterNotes);
        if (!all.empty() && part.thing->track != all[0]->track) return noStep("wrong_kind", "Only parts of one track can be glued. Copy them to one track first with part.copy.");
        all.push_back(part.thing);
    }
    std::stable_sort(all.begin(), all.end(), [](const ThingRef& a, const ThingRef& b) { return planOf(*a).start < planOf(*b).start; });
    const ThingRef whole = all[0];

    Pieces w;
    edit::Description& d = w.shown;
    Thing::Plan then = planOf(*whole);
    then.notes.clear();
    std::vector<Words> ranges;
    for (const ThingRef& p : all) {
        const Thing::Plan& plan = planOf(*p);
        ranges.push_back(barsOf(plan.start, plan.end, draft.bars));
        for (host::Note n : plan.notes) {
            if (n.start < plan.start - kTick / 2 || n.start > plan.end - kTick / 2) continue;       // not heard: lost
            n.id = 0;
            n.length = std::min(n.length, plan.end - n.start);
            then.notes.push_back(n);
        }
        then.end = std::max(then.end, plan.end);
        needAll(d, *p, draft.step);
    }
    std::stable_sort(then.notes.begin(), then.notes.end(), [](const host::Note& a, const host::Note& b) { return a.start < b.start; });
    d.noun = say("part");
    d.count = (int32_t)all.size();
    d.target = { whole->track->label, whole->label };
    d.title = say("Glue {0} on {1}", plural((int64_t)all.size(), say("part")), whole->track->label);
    d.old.text = listOf(ranges, 3);
    d.wanted.text = barsOf(then.start, then.end, draft.bars);
    d.note = say("Put back only as the newest change");
    for (double at : { then.start, then.end - 2 * host::kSamePlace })
        if (const auto bar = draft.bars.around(at)) w.bars.push_back(*bar);
    whole->plan = then;
    for (size_t i = 1; i < all.size(); ++i) {
        all[i]->over = "glues this part into another one: that one is the whole";
        if (!all[i]->made) draft.deletedParts.insert(all[i]->handle);
    }
    if (std::string why = callIt(args["as"], whole, draft); !why.empty()) return noStep("bad_name", std::move(why));
    draft.touches(whole);
    w.from = all;
    w.made = { whole };
    w.make = [all] {
        std::vector<uint64_t> parts;
        double end = all[0]->end;
        for (const ThingRef& p : all) parts.push_back(p->handle), end = std::max(end, p->end);
        uint64_t made = 0;
        const host::Outcome o = host::glueParts(parts, made);
        if (!o.ok) return o;
        for (const ThingRef& p : all) {             // the earlier steps on them find the whole
            p->handle = made;
            p->start = all[0]->start, p->end = end;
            p->name = all[0]->name;
        }
        return o;
    };
    const auto remake = remakeOf(w.from, w.made, draft);
    return { std::make_unique<PiecesStep>(std::move(w), remake, draft.edit()), {}, [whole] { return atHand(*whole) && host::readPart(whole->handle) ? host::partId(whole->handle) : std::string(); }, {}, {}, {}, {},
             [whole, remake] { return remake->look() ? Json::object().set("notes", notesIn(*whole)) : back(*remake); } };
}

} // namespace cunductor::requests
