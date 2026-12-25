// {"kind":"audio.delete","event":"a-.."}
#include "cunductor/host.h"
#include "cunductor/song_part.h"
#include "cunductor/texts.h"
#include "event_plan.h"
#include "event_step.h"
#include "kept_version.h"
#include "names.h"
#include "old_and_new.h"

namespace cunductor::requests {
namespace {

// From the moment before it was deleted.
struct Kept {
    std::unique_ptr<host::KeptEvent> copy;
    uint64_t track = 0;
    int version = 0;                // host::TrackVersion::id of the version it was in
};

} // namespace

MadeStep audioDelete(const Json& args, TaskDraft& draft)
{
    if (const std::string why = host::audioMissing(); !why.empty() || !draft.song()) return noStep("unavailable", "Audio events cannot be deleted here: " + why + '.');
    const Meant event = eventMeant(args["event"].str(), draft);
    if (!event.thing) return noStep(event.reason, event.why);
    const ThingRef& e = event.thing;
    if (const std::string why = whyNot(*e); !why.empty()) return noStep("locked", why);
    Audio& a = *e->audio;
    if (e->copied && a.root == e->step) return noStep("made_here", "This task makes that copy itself: leave out the step that makes it.");

    const int step = (int)draft.step;
    edit::Description d;
    d.action = edit::Action::Delete;
    d.replaces = true;
    d.noun = say("audio event");
    d.target = { a.last().track->label, e->label };
    d.title = say("Delete audio {0} on {1}", e->label, a.last().track->label);
    d.old.text = textOf(a.last().is, *a.last().track, kPlace, draft.bars);
    if (!host::KeptEvent::can()) d.note = say("Put back only as the newest change");
    d.needs = needsToRemake(*e);
    if (const ThingRef before = a.last().before.lock()) crossfadeOff(before, draft);
    crossfadeOff(e, draft);
    nextState(e, draft);
    a.deleted = true;

    const auto kept = std::make_shared<Kept>();
    const auto was = [e, step]() -> const Audio::State& { return stateOf(*e, step, false); };
    const auto reach = [all = draft.events, step](bool there) { arriveAll(*all, step, there); };
    Deleted gone;
    gone.thing = e;
    gone.shown = std::move(d);
    gone.remove = [e, kept, reach] {
        kept->track = e->track->handle;
        kept->version = activeVersion(kept->track);
        kept->copy = host::KeptEvent::of(e->handle);
        const host::Outcome o = host::deleteEvents({ e->handle });
        if (o.ok) e->audio->takenOut = true, reach(true);
        return o;
    };
    gone.gone = [e, kept]() -> std::optional<bool> {
        if (atHand(*e) && host::readEvent(e->handle)) return false;
        if (e->audio->madeStill && !e->audio->madeStill()) return false;
        return showsVersion(kept->track, kept->version) ? std::optional<bool>(true) : std::nullopt;
    };
    gone.onlyByUndo = [kept]() -> Words {
        if (!kept->copy) return edit::undoBringsItBack();
        if (host::holdsParts(kept->track) == host::Holds::Gone) return say("its track is not in the project any more");
        return showsVersion(kept->track, kept->version) ? Words() : say("it was in a version of its track that is not active now");
    };
    gone.write = [e, kept, was, reach] {
        uint64_t again = 0;
        host::Outcome o = kept->copy->writeAgain(kept->track, again);
        if (!o.ok) return o;
        e->handle = again;
        reach(false);
        return crossfadeAgain(*e, was());
    };
    gone.missing = [e, was] { return crossfadeMissing(*e, was()); };
    return { deletion(std::move(gone), draft.edit()), {}, {}, {}, {}, {}, {}, [e, step] { return backAs(*e, step); } };
}

} // namespace cunductor::requests
