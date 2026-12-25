// {"kind":"track.rename","track":"t-..","name":"Bass"}
#include "cunductor/texts.h"
#include "cunductor/song_track.h"
#include "list.h"
#include "old_and_new.h"

namespace cunductor::requests {

MadeStep trackRename(const Json& args, TaskDraft& draft)
{
    if (!draft.song()) return noStep("unavailable", "Tracks cannot be renamed here: " + host::arrangeMissing() + '.');
    const Meant track = trackMeant(args["track"].str(), draft);
    if (!track.thing) return noStep(track.reason, track.why);
    const ThingRef& t = track.thing;
    if (t->made) return noStep("made_here", "This task makes that track itself: give it the name there.");
    const std::string type = host::readTrack(t->handle)->type;
    if (type == "folder" || type == "instrument_stack" || type == "other") return noStep("wrong_kind", "This kind of track cannot be renamed here.");
    const std::string wanted = cleanName(args["name"]), old = t->name;
    if (wanted.empty()) return noStep("bad_name", "The \"name\" of a track has 1 to " + std::to_string(kMaxName) + " characters.");
    if (!draft.claim("name of " + keyOf(t))) return noStep("twice", "An earlier step of this task renames this track already.");
    if (wanted == old) return noStep("no_change", "The track is called that already.");

    OldAndNew v;
    v.thing = t;
    v.shown.looks = true;
    v.shown.noun = say("name");
    v.shown.target = { t->label };
    v.shown.title = say("Rename track {0}", t->label);
    v.shown.old.text = old;
    v.shown.wanted.text = wanted;
    v.other = say("the track was renamed");
    v.shows = [t] {
        const std::optional<host::Track> now = host::readTrack(t->handle);
        return now ? now->name : std::string();
    };
    v.set = [t, old, wanted](bool there) { return host::renameTrack(t->handle, there ? wanted : old); };
    v.known = [t, old, wanted](bool there) { t->name = there ? wanted : old, t->was = there ? old : wanted; };
    v.now = [t, old, wanted] {
        const std::optional<host::Track> now = host::readTrack(t->handle);
        return !now ? OldAndNew::Now::Gone : now->name == wanted ? OldAndNew::Now::New : now->name == old ? OldAndNew::Now::Old : OldAndNew::Now::Other;
    };
    draft.touches(t);
    return { oldAndNew(std::move(v), draft.edit()), {}, {}, {}, {}, {}, {} };
}

} // namespace cunductor::requests
