// {"kind":"part.rename","part":"m-..","name":"Chorus 2"}
#include "cunductor/texts.h"
#include "cunductor/song_part.h"
#include "list.h"
#include "old_and_new.h"

namespace cunductor::requests {

MadeStep partRename(const Json& args, TaskDraft& draft)
{
    if (!draft.song()) return noStep("unavailable", "Parts cannot be renamed here: " + host::arrangeMissing() + '.');
    const Meant part = partMeant(args["part"].str(), draft);
    if (!part.thing) return noStep(part.reason, part.why);
    const ThingRef& p = part.thing;
    if (p->made && !p->id && !p->cut) return noStep("made_here", "This task makes that part itself: give it the name there.");
    const std::string wanted = cleanName(args["name"]), old = p->name;
    if (wanted.empty()) return noStep("bad_name", "The \"name\" of a part has 1 to " + std::to_string(kMaxName) + " characters.");
    if (!draft.claim("name of " + keyOf(p))) return noStep("twice", "An earlier step of this task renames this part already.");
    if (wanted == old) return noStep("no_change", "The part is called that already.");
    planOf(*p).name = wanted;

    OldAndNew v;
    v.thing = p;
    v.shown.looks = true;
    v.shown.noun = say("name");
    v.shown.target = { p->track->label, p->label };
    v.shown.title = say("Rename part {0} on {1}", p->label, p->track->label);
    v.shown.old.text = old;
    v.shown.wanted.text = wanted;
    if (p->made) v.shown.needs = { p->step };
    v.other = say("the part was renamed");
    v.shows = [p] {
        const std::optional<host::Part> now = host::readPart(p->handle);
        return now ? now->name : std::string();
    };
    v.set = [=](bool there) { return host::changePart(p->handle, { {}, {}, there ? wanted : old, {} }); };
    v.known = [=](bool there) { p->name = there ? wanted : old; };
    v.now = [=] {
        const std::optional<host::Part> now = host::readPart(p->handle);
        return !now ? OldAndNew::Now::Gone : host::isCalled(*now, wanted) ? OldAndNew::Now::New : host::isCalled(*now, old) ? OldAndNew::Now::Old : OldAndNew::Now::Other;
    };
    draft.touches(p);
    return { oldAndNew(std::move(v), draft.edit()), {}, {}, {}, {}, {}, {} };
}

} // namespace cunductor::requests
