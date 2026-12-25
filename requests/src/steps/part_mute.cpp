// {"kind":"part.mute","part":"m-..","mute":true}
#include "cunductor/texts.h"
#include "cunductor/song_part.h"
#include "list.h"
#include "old_and_new.h"

namespace cunductor::requests {

MadeStep partMute(const Json& args, TaskDraft& draft)
{
    if (!draft.song()) return noStep("unavailable", "Parts cannot be muted here: " + host::arrangeMissing() + '.');
    if (!args["mute"].isBool()) return noStep("bad_step", "\"mute\" is true or false.");
    const Meant part = partMeant(args["part"].str(), draft);
    if (!part.thing) return noStep(part.reason, part.why);
    const ThingRef& p = part.thing;
    const bool wanted = args["mute"].boolOr(true);
    Thing::Plan& plan = planOf(*p);
    if (plan.muted == wanted) return noStep("no_change", wanted ? "The part is muted already." : "The part is not muted.");
    if (!draft.claim("mute of " + keyOf(p))) return noStep("twice", "An earlier step of this task mutes this part already.");
    plan.muted = wanted;

    OldAndNew v;
    v.thing = p;
    v.shown.noun = say("part");
    v.shown.target = { p->track->label, p->label };
    v.shown.title = wanted ? say("Mute part {0} on {1}", p->label, p->track->label) : say("Unmute part {0} on {1}", p->label, p->track->label);
    v.shown.old.text = wanted ? say("not muted") : say("muted");
    v.shown.wanted.text = wanted ? say("muted") : say("not muted");
    if (p->made) v.shown.needs = { p->step };
    v.set = [=](bool there) { return host::changePart(p->handle, { {}, {}, {}, there == wanted }); };
    v.now = [=] {
        const std::optional<host::Part> now = host::readPart(p->handle);
        return !now ? OldAndNew::Now::Gone : now->muted == wanted ? OldAndNew::Now::New : OldAndNew::Now::Old;
    };
    draft.touches(p);
    return { oldAndNew(std::move(v), draft.edit()), {}, {}, {}, {}, {}, {} };
}

} // namespace cunductor::requests
