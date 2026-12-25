// {"kind":"part.move","part":"m-..","bar":9,"beat":1,"bars":4}: another start, another length, or both
#include <cmath>

#include "cunductor/texts.h"
#include "cunductor/song_part.h"
#include "list.h"
#include "names.h"
#include "new_part.h"
#include "old_and_new.h"

namespace cunductor::requests {

MadeStep partMove(const Json& args, TaskDraft& draft)
{
    if (!draft.song()) return noStep("unavailable", "Parts cannot be moved here: " + host::arrangeMissing() + '.');
    const Meant part = partMeant(args["part"].str(), draft);
    if (!part.thing) return noStep(part.reason, part.why);
    const ThingRef& p = part.thing;
    if (p->made && !p->id && !p->cut) return noStep("made_here", "This task makes that part itself: give its place there.");
    if (args["bar"].isNull() && args["bars"].isNull()) return noStep("bad_step", "It needs \"bar\", where the part goes, or \"bars\", its new length.");
    Thing::Plan& plan = planOf(*p);
    const double oldStart = plan.start, oldEnd = plan.end;
    double start = oldStart;
    if (!args["bar"].isNull())
        if (const std::string why = readPlace(args["bar"], args["beat"].isNull() ? Json(1) : args["beat"], draft.bars, start); !why.empty()) return noStep("out_of_range", why + '.');
    double end = start + oldEnd - oldStart;
    if (!args["bars"].isNull()) {
        const int64_t bars = args["bars"].intOr(0);
        const std::optional<host::Bar> in = draft.bars.around(start);
        const std::optional<host::Bar> after = in && bars >= 1 && bars < 100000 ? draft.bars.number(in->number + (int)bars) : std::nullopt;
        if (!after) return noStep("bad_step", "\"bars\" is the length in whole bars, at least 1.");
        end = after->start + start - in->start;
    }
    if (end > draft.song()->length + host::kSamePlace)
        return noStep("out_of_range", "The part would end after bar " + std::to_string(draft.song()->lastBar) + ", the last one of the project. The user can make the project longer in Project Setup.");
    const auto same = [](double a, double b) { return std::fabs(a - b) < host::kSamePlace; };
    if (same(start, oldStart) && same(end, oldEnd)) return noStep("no_change", "The part is there already.");
    if (!draft.claim("place of " + keyOf(p))) return noStep("twice", "An earlier step of this task moves this part already.");

    OldAndNew v;
    v.thing = p;
    v.shown.noun = say("part");
    v.shown.target = { p->track->label, p->label };
    v.shown.title = same(start, oldStart) ? say("Change the length of part {0} on {1}", p->label, p->track->label) : say("Move part {0} on {1}", p->label, p->track->label);
    v.shown.old.text = barsOf(oldStart, oldEnd, draft.bars);
    v.shown.wanted.text = barsOf(start, end, draft.bars);
    v.shown.warning = onTopOf(*p->track, start, end, p.get(), draft);
    if (p->made) v.shown.needs = { p->step };
    v.other = say("{0} was moved or resized", say("the part"));
    v.shows = [p] {
        host::Bars bars;
        const std::optional<host::Part> now = host::readPart(p->handle);
        return now ? barsOf(now->start, now->end, bars) : Words();
    };
    v.set = [=](bool there) { return host::changePart(p->handle, { there ? start : oldStart, there ? end : oldEnd, {}, {} }); };
    v.known = [=](bool there) { p->start = there ? start : oldStart, p->end = there ? end : oldEnd; };
    v.now = [=] {
        const std::optional<host::Part> now = host::readPart(p->handle);
        return !now ? OldAndNew::Now::Gone : same(now->start, start) && same(now->end, end) ? OldAndNew::Now::New
               : same(now->start, oldStart) && same(now->end, oldEnd) ? OldAndNew::Now::Old : OldAndNew::Now::Other;
    };
    for (host::Note& n : plan.notes) n.start += start - oldStart;
    plan.start = start;
    plan.end = end;
    draft.touches(p);
    return { oldAndNew(std::move(v), draft.edit()), {}, {}, {}, {}, {}, {} };
}

} // namespace cunductor::requests
