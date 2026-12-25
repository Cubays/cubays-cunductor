// {"kind":"part.delete","part":"m-.."}
#include <algorithm>
#include <memory>

#include "cunductor/counted.h"
#include "cunductor/texts.h"
#include "cunductor/kept_part.h"
#include "cunductor/song_part.h"
#include "cunductor/track_version.h"
#include "cunductor/unseen.h"
#include "kept_version.h"
#include "list.h"
#include "names.h"
#include "old_and_new.h"
#include "remake.h"

namespace cunductor::requests {
namespace {

// Kept from the moment before the part was deleted.
struct Kept {
    std::unique_ptr<host::KeptPart> copy;
    int version = 0;                // host::TrackVersion::id of the version it was in
};

} // namespace

MadeStep partDelete(const Json& args, TaskDraft& draft)
{
    if (!draft.song()) return noStep("unavailable", "Parts cannot be deleted here: " + host::arrangeMissing() + '.');
    const Meant part = partMeant(args["part"].str(), draft);
    if (!part.thing) return noStep(part.reason, part.why);
    const ThingRef& p = part.thing;
    if (p->made && !p->id && !p->cut) return noStep("made_here", "This task makes that part itself: leave out the step that makes it.");
    const Thing::Plan& plan = planOf(*p);

    edit::Description d;
    d.action = edit::Action::Delete;
    d.replaces = true;
    d.noun = say("part");
    d.target = { p->track->label, p->label };
    d.title = say("Delete part {0} on {1}", p->label, p->track->label);
    d.old.text = say(texts::kPair, barsOf(plan.start, plan.end, draft.bars), plural((int64_t)plan.notes.size(), say("note")));
    d.note = host::KeptPart::can() ? say("Put back is exact only as the newest change") : say("Put back only as the newest change");
    draft.deletedParts.insert(p->made ? p->id : p->handle);
    if (p->made) d.needs = { p->step };
    p->over = "deletes this part";

    const auto kept = std::make_shared<Kept>();
    Deleted gone;
    gone.thing = p;
    gone.shown = std::move(d);
    gone.remove = [p, kept] {
        kept->version = activeVersion(p->track->handle);
        kept->copy = host::KeptPart::of(p->handle);
        return host::deletePart(p->handle);
    };
    gone.gone = [p, kept]() -> std::optional<bool> {
        if (host::readPart(p->handle) || (!p->remakes.empty() && !p->remakes.back()->look())) return false;
        // Where this task has made the version the part was in, it is not gone from there any more once that version is taken back.
        const std::vector<host::TrackVersion> all = p->version ? host::versionsOf(p->track->handle) : std::vector<host::TrackVersion>{};
        if (p->version && std::none_of(all.begin(), all.end(), [&](const host::TrackVersion& v) { return v.id == p->version; })) return false;
        return showsVersion(p->track->handle, kept->version) ? std::optional<bool>(true) : std::nullopt;
    };
    gone.onlyByUndo = [p, kept]() -> Words {
        if (!kept->copy) return edit::undoBringsItBack();
        if (host::holdsParts(p->track->handle) == host::Holds::Gone) return say("its track is not in the project any more");
        return showsVersion(p->track->handle, kept->version) ? Words() : say("it was in a version of its track that is not active now");
    };
    gone.write = [p, kept] { return kept->copy->writeAgain(p->track->handle); };
    return { deletion(std::move(gone), draft.edit()), {}, {}, {}, {}, {}, {} };
}

} // namespace cunductor::requests
