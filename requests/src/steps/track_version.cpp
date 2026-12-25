// {"kind":"version.create","track":"t-..","copy":true,"name":"Take 2"}, {"kind":"version.switch","track":"t-..","version":1},
// {"kind":"version.rename","track":"t-..","version":1,"name":"First idea"}: Cubase's Track Versions, for an alternative that leaves
// what is there as it is
#include <algorithm>

#include "cunductor/texts.h"
#include "cunductor/host.h"
#include "cunductor/song_part.h"
#include "cunductor/track_version.h"
#include "cunductor/unseen.h"
#include "event_tempo.h"
#include "event_thing.h"
#include "list.h"
#include "old_and_new.h"

namespace cunductor::requests {
namespace {

int indexOf(const std::vector<host::TrackVersion>& all, int id)
{
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i].id == id) return (int)i;
    return -1;
}
int activeOf(const std::vector<host::TrackVersion>& all)
{
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i].active) return (int)i;
    return -1;
}

class NewVersion final : public edit::Step {
public:
    // name: "" = the one Cubase gives. parts, events: what a copy holds, each with the id of the one it is copied from
    NewVersion(ThingRef track, bool copy, std::string name, std::vector<ThingRef> parts, std::vector<ThingRef> events, edit::Description shown, std::shared_ptr<SongEdit> edit)
        : track_(std::move(track)), copy_(copy), name_(std::move(name)), parts_(std::move(parts)), events_(std::move(events)), shown_(std::move(shown)), edit_(std::move(edit)) {}

    edit::Description describe() const override { return shown_; }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }

    edit::Check check() override { return ready(*track_, *edit_); }
    edit::Progress write() override
    {
        const std::vector<uint64_t> before = host::partsOf(track_->handle);
        const std::vector<host::AudioEvent> audio = host::eventsOf(track_->handle);
        const int from = activeOf(host::versionsOf(track_->handle));
        int index = -1;
        if (const host::Outcome o = host::newVersion(track_->handle, copy_, index); !o.ok) return progressOf(o);
        const std::vector<host::TrackVersion> all = host::versionsOf(track_->handle);
        if (from < 0 || index < 0 || index >= (int)all.size()) return { edit::Progress::Status::Nothing, say("the new version cannot be read") };
        id_ = all[(size_t)index].id;
        back_ = all[(size_t)from].id;           // the only one of a track has none before this
        const std::vector<uint64_t> now = host::partsOf(track_->handle);        // the same parts in the same order
        for (const ThingRef& p : parts_) {
            const size_t i = (size_t)(std::find(before.begin(), before.end(), p->id) - before.begin());
            if (now.size() != before.size() || i == before.size()) return { edit::Progress::Status::Nothing, say("there are other parts on the track than when this was shown") };
            p->handle = now[i];
            p->visit = host::visit();
            p->version = id_;
        }
        const std::vector<host::AudioEvent> copied = host::eventsOf(track_->handle);
        for (const ThingRef& e : events_) {
            const size_t i = (size_t)(std::find_if(audio.begin(), audio.end(), [&](const host::AudioEvent& a) { return a.id == e->id; }) - audio.begin());
            if (copied.size() != audio.size() || i == audio.size()) return { edit::Progress::Status::Nothing, say("there are other parts on the track than when this was shown") };
            e->handle = copied[i].id;
            e->visit = host::visit();
            e->version = id_;
            arrive(*e, e->audio->states[0].step, true);
        }
        return name_.empty() ? edit::Progress{ edit::Progress::Status::Done, {} } : progressOf(host::renameVersion(track_->handle, index, name_));
    }
    std::optional<edit::Reading> readBack() override
    {
        if (there() != true) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("the new version is not on the track") };
        left_ = host::printOfTrack(track_->handle);     // with what the other steps of this task have done to it
        const std::vector<host::TrackVersion> all = host::versionsOf(track_->handle);
        const std::string& now = all[(size_t)indexOf(all, id_)].name;
        if (!name_.empty() && now != name_) return edit::Reading{ edit::Result::DifferentValue, edit::Value{ now, {} }, {} };
        return edit::Reading{ edit::Result::Applied, std::nullopt, {} };
    }

    void undone() override { there_ = false; }
    std::optional<bool> there() override
    {
        if (!atHand(*track_)) return there_;
        const bool found = indexOf(host::versionsOf(track_->handle), id_) >= 0;
        // Undo gives Cubase's number back too, and the next version he makes himself has it: only his Redo brings ours back.
        if (!found || there_ != false || edit_->isNewest()) there_ = found;
        return there_;
    }
    edit::Check checkPutBack(bool over) override
    {
        if (there() == false) return nothingThere();
        if (!atHand(*track_)) return refuses(notFoundAgain(say("the track")));
        const std::vector<host::TrackVersion> all = host::versionsOf(track_->handle);
        if (indexOf(all, back_) < 0) return refuses(say("the version that was active before is not on the track any more"), edit::Refusal::HasChanged);
        Since since;
        const bool shown = indexOf(all, id_) == activeOf(all);
        if (!shown) since.was(say("another version of the track is active now"));
        const std::optional<uint64_t> now = shown ? host::printOfTrack(track_->handle) : std::nullopt;     // of the active one only
        told_ = over || (now && left_);
        if (now && left_ && *now != *left_) since.was(say("the new version was changed"));
        return since.check(over);
    }
    Words onlyByUndo() override { return told_ ? Words() : say("it cannot be read whether the new version was changed since"); }
    edit::Progress putBack() override
    {
        const std::vector<host::TrackVersion> all = host::versionsOf(track_->handle);
        const int mine = indexOf(all, id_);
        if (const host::Outcome o = host::switchVersion(track_->handle, indexOf(all, back_)); !o.ok) return progressOf(o);
        return progressOf(host::deleteVersion(track_->handle, mine));
    }
    std::optional<edit::Reading> readPutBack() override
    {
        return edit::Reading{ there() == false ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt, {} };
    }

private:
    const ThingRef track_;
    const bool copy_;
    const std::string name_;
    const std::vector<ThingRef> parts_, events_;
    const edit::Description shown_;
    const std::shared_ptr<SongEdit> edit_;
    int id_ = 0, back_ = 0;                     // of the new version, and of the one that was active before
    std::optional<uint64_t> left_;              // host::printOfTrack as this task has left the version
    bool told_ = false;                         // ... and then and now it could be read
    std::optional<bool> there_;                 // as last seen
};

// Which track, and its versions.
MadeStep versionedTrack(const Json& args, TaskDraft& draft, ThingRef& t, std::vector<host::TrackVersion>& versions)
{
    if (!draft.song()) return noStep("unavailable", "Track versions cannot be used here: " + host::arrangeMissing() + '.');
    const Meant track = trackMeant(args["track"].str(), draft);
    if (!track.thing) return noStep(track.reason, track.why);
    t = track.thing;
    if (t->made) return noStep("made_here", "This task makes that track itself: it is empty and needs no other version.");
    versions = host::versionsOf(t->handle);
    if (versions.empty() || activeOf(versions) < 0) return noStep("wrong_kind", "This kind of track has no versions, or they cannot be read here.");
    return {};
}
// ... for a step after which another one is active: no earlier step has done anything to its parts, whose ids end with the version.
MadeStep trackFor(const Json& args, TaskDraft& draft, ThingRef& t, std::vector<host::TrackVersion>& versions)
{
    if (MadeStep no = versionedTrack(args, draft, t, versions); !no.reason.empty()) return no;
    if (!draft.claim("version of " + keyOf(t))) return noStep("twice", "An earlier step of this task changes the version of this track already.");
    bool touched = !t->planned.empty();
    for (uint64_t id : host::partsOf(t->handle)) touched |= draft.deletedParts.count(id) || draft.existing(Thing::Kind::Part, id);
    for (const host::AudioEvent& e : host::eventsOf(t->handle)) touched |= !!draft.existing(Thing::Kind::Event, e.id);
    if (touched) return noStep("wrong_order", "This step has to come before all steps for the parts and the audio events of this track: what they did would stay in the version before.");
    return {};
}
MadeStep badName() { return noStep("bad_name", "The \"name\" of a version has 1 to " + std::to_string(kMaxName) + " characters."); }
MadeStep noVersion(size_t versions) { return noStep("out_of_range", "The track has " + std::to_string(versions) + " version(s), counted from 1."); }
MadeStep noNames() { return noStep("unavailable", "Track versions cannot be named here: this Cubays is too old for it."); }

} // namespace

MadeStep versionCreate(const Json& args, TaskDraft& draft)
{
    ThingRef t;
    std::vector<host::TrackVersion> versions;
    if (!args["copy"].isBool()) return noStep("bad_step", "\"copy\" is true or false.");
    const std::string name = cleanName(args["name"]);
    if (!args["name"].isNull() && name.empty()) return badName();
    if (!name.empty() && !host::canNameVersions()) return noNames();
    if (MadeStep no = trackFor(args, draft, t, versions); !no.reason.empty()) return no;
    const bool copy = args["copy"].boolOr(true);
    const int active = activeOf(versions);

    std::vector<ThingRef> parts;
    for (uint64_t id : host::partsOf(t->handle)) {
        if (!copy) {
            draft.hidden.insert(id);
            continue;
        }
        const std::optional<host::Part> now = host::readPart(id);
        if (!now) continue;
        auto part = std::make_shared<Thing>();
        part->kind = Thing::Kind::Part;
        part->made = true;
        part->copied = true;
        part->step = draft.step;
        part->id = id;
        part->name = part->label = now->name;
        part->track = t;
        part->start = now->start;
        part->end = now->end;
        part->plan = Thing::Plan{ now->start, now->end, now->muted, host::notesOf(id), now->name };
        draft.existing(Thing::Kind::Part, id) = part;
        parts.push_back(part);
    }
    std::vector<ThingRef> events;
    const std::vector<host::AudioEvent> audio = host::eventsOf(t->handle);
    for (const host::AudioEvent& now : audio) {
        if (!copy) {
            draft.hidden.insert(now.id);
            continue;
        }
        const ThingRef from = eventThing(now.id, draft);
        if (!from) continue;
        catchUpWithTempo(draft);
        const ThingRef event = newEvent({ 0, from->audio->last().is, t, {}, {}, {}, from->audio->last().linearAt }, draft);
        event->audio->moved = from->audio->moved;
        event->id = now.id;
        event->audio->clip = from->audio->clip;
        event->audio->madeStill = [track = t, self = std::weak_ptr<Thing>(event)] {
            const ThingRef e = self.lock();
            return !e || indexOf(host::versionsOf(track->handle), e->version) >= 0;
        };
        events.push_back(event);
    }
    for (const ThingRef& e : events) {              // crossfaded as those they are copies of
        const ThingRef after = draft.existing(Thing::Kind::Event, e->id)->audio->last().after.lock();
        for (const ThingRef& other : events)
            if (after && other->id == after->handle) e->audio->states[0].after = other, other->audio->states[0].before = e;
    }
    for (const ThingRef& e : events) draft.existing(Thing::Kind::Event, e->id) = e;
    edit::Description d;
    d.action = edit::Action::Create;
    d.noun = say("track version");
    d.target = { t->label };
    d.title = say("New version of track {0}", t->label);
    const Words holds = copy ? say("a copy of \"{0}\"", versions[(size_t)active].name) : say("empty");
    d.wanted.text = name.empty() ? holds : say("\"{0}\", {1}", name, holds);
    draft.touches(t);
    return { std::make_unique<NewVersion>(t, copy, name, std::move(parts), std::move(events), std::move(d), draft.edit()), {}, {}, {}, {}, {}, {} };
}

MadeStep versionSwitch(const Json& args, TaskDraft& draft)
{
    ThingRef t;
    std::vector<host::TrackVersion> versions;
    if (MadeStep no = trackFor(args, draft, t, versions); !no.reason.empty()) return no;
    const int64_t number = args["version"].intOr(0);
    if (number < 1 || number > (int64_t)versions.size()) return noVersion(versions.size());
    const int place = (int)number - 1, active = activeOf(versions);
    if (place == active) return noStep("no_change", "That version is the active one already.");
    for (uint64_t id : host::partsOf(t->handle)) draft.hidden.insert(id);
    for (const host::AudioEvent& e : host::eventsOf(t->handle)) draft.hidden.insert(e.id);

    const int to = versions[(size_t)place].id, back = versions[(size_t)active].id;
    OldAndNew v;
    v.thing = t;
    v.shown.noun = say("track version");
    v.shown.target = { t->label };
    v.shown.title = say("Switch the version of track {0}", t->label);
    v.shown.old.text = versions[(size_t)active].name;
    v.shown.wanted.text = versions[(size_t)place].name;
    v.other = say("another version of the track is active now");
    v.shows = [t] {
        const std::vector<host::TrackVersion> all = host::versionsOf(t->handle);
        const int at = activeOf(all);
        return at < 0 ? std::string() : all[(size_t)at].name;
    };
    v.set = [t, to, back](bool there) {
        const int at = indexOf(host::versionsOf(t->handle), there ? to : back);
        return at < 0 ? host::Outcome{ false, say("that version is not on the track any more") } : host::switchVersion(t->handle, at);
    };
    v.now = [t, to, back] {
        const std::vector<host::TrackVersion> all = host::versionsOf(t->handle);
        const int at = activeOf(all), now = at < 0 ? 0 : all[(size_t)at].id;
        return at < 0 ? OldAndNew::Now::Gone : now == to ? OldAndNew::Now::New : now == back ? OldAndNew::Now::Old : OldAndNew::Now::Other;
    };
    draft.touches(t);
    return { oldAndNew(std::move(v), draft.edit()), {}, {}, {}, {}, {}, {} };
}

MadeStep versionRename(const Json& args, TaskDraft& draft)
{
    ThingRef t;
    std::vector<host::TrackVersion> versions;
    if (MadeStep no = versionedTrack(args, draft, t, versions); !no.reason.empty()) return no;
    if (!host::canNameVersions()) return noNames();
    if (versions.size() < 2) return noStep("one_version", "The track has only one version, and Cubase gives that no name. version.create makes another one, with a name.");
    const int64_t number = args["version"].isNull() ? activeOf(versions) + 1 : args["version"].intOr(0);
    if (number < 1 || number > (int64_t)versions.size()) return noVersion(versions.size());
    const std::string wanted = cleanName(args["name"]), old = versions[(size_t)number - 1].name;
    const int id = versions[(size_t)number - 1].id;
    if (wanted.empty()) return badName();
    if (!draft.claim("version name " + std::to_string(id) + ' ' + keyOf(t))) return noStep("twice", "An earlier step of this task renames this version already.");
    if (wanted == old) return noStep("no_change", "The version is called that already.");

    const auto name = [t, id] {
        const std::vector<host::TrackVersion> all = host::versionsOf(t->handle);
        const int at = indexOf(all, id);
        return at < 0 ? std::string() : all[(size_t)at].name;
    };
    OldAndNew v;
    v.thing = t;
    v.shown.looks = true;
    v.shown.noun = say("name");
    v.shown.target = { t->label, old };
    v.shown.title = say("Rename track version {0} of {1}", old, t->label);
    v.shown.old.text = old;
    v.shown.wanted.text = wanted;
    v.other = say("the version was renamed");
    v.shows = name;
    v.set = [t, id, old, wanted](bool there) {
        const int at = indexOf(host::versionsOf(t->handle), id);
        return at < 0 ? host::Outcome{ false, say("that version is not on the track any more") } : host::renameVersion(t->handle, at, there ? wanted : old);
    };
    v.now = [name, old, wanted] {
        const std::string now = name();
        return now.empty() ? OldAndNew::Now::Gone : now == wanted ? OldAndNew::Now::New : now == old ? OldAndNew::Now::Old : OldAndNew::Now::Other;
    };
    draft.touches(t);
    return { oldAndNew(std::move(v), draft.edit()), {}, {}, {}, {}, {}, {} };
}

} // namespace cunductor::requests
