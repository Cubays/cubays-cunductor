#include <algorithm>
#include <cmath>
#include <iterator>
#include <string_view>

#include "cunductor/texts.h"
#include "cunductor/chain.h"
#include "cunductor/clean_text.h"
#include "cunductor/edit_history.h"
#include "cunductor/host.h"
#include "cunductor/messages.h"
#include "cunductor/mixer.h"
#include "cunductor/song_part.h"
#include "cunductor/song_track.h"
#include "cunductor/track_version.h"
#include "event_thing.h"
#include "list.h"
#include "names.h"
#include "song_clock.h"
#include "thing.h"

namespace cunductor::requests {
namespace {

constexpr size_t kMaxRow = 120;         // characters of a row in Cubase's Edit History
constexpr int kMostWaits = 12;          // of edit::kRetryMs: Cubase holds it open for about three seconds

edit::Check said(const host::Outcome& o) { return o.ok ? goes() : refuses(o.why, o.left ? edit::Refusal::LeftBehind : edit::Refusal::StepRefused); }

const char* wordFor(Thing::Kind kind) { return kind == Thing::Kind::Track ? "track" : kind == Thing::Kind::Event ? "audio event" : "part"; }
Words named(const Thing& thing) { return thing.kind == Thing::Kind::Track ? say("the track \"{0}\"", thing.name) : thing.kind == Thing::Kind::Event ? say("the audio \"{0}\"", thing.name) : say("the part \"{0}\"", thing.name); }

Meant named(const std::string& ref, Thing::Kind kind, TaskDraft& draft)
{
    const ThingRef t = draft.named(ref);
    if (!t) return { nullptr, "unknown_name", "No earlier step of this task makes something with \"as\": \"" + ref + "\"." };
    if (t->kind != kind) return { nullptr, "wrong_kind", '"' + ref + "\" is " + (t->kind == Thing::Kind::Event ? "an " : "a ") + wordFor(t->kind) + ". Here goes a " + wordFor(kind) + '.' };
    return { t, "", {} };
}

Meant notFound(host::Found f, Thing::Kind kind)
{
    const std::string word = wordFor(kind);
    if (f == host::Found::UnknownId) return { nullptr, code::unknownId, "There is no " + word + " with that id." };
    if (f == host::Found::OldId) return { nullptr, code::oldId, "The id of the " + word + " is from before a project switch or a reload." };
    return { nullptr, code::gone, "The " + word + " is not in the project any more." };
}

Meant deletedBefore(Thing::Kind kind)
{
    return { nullptr, "deleted_before", std::string("An earlier step of this task deletes this ") + wordFor(kind) + ", or the track it is on." };
}

ThingRef trackThing(uint64_t handle, TaskDraft& draft)
{
    ThingRef& t = draft.existing(Thing::Kind::Track, handle);
    if (t) return t;
    const std::optional<host::Track> track = host::readTrack(handle);
    if (!track) return nullptr;
    t = std::make_shared<Thing>();
    t->handle = handle;
    t->visit = host::visit();
    t->channel = host::channelOf(handle);
    t->type = track->type;
    t->name = track->name;
    const host::TrackNames::Spot spot = draft.tracks().spot(handle);
    t->label = trackLabel(track->name, spot);
    if (spot.same > 1) t->row = spot.row;
    t->rowsMoved = draft.rowsMoved;
    t->midi = track->type == std::string("midi");
    t->isFolder = track->isFolder;
    return t;
}

constexpr TrackKind kKinds[] = {
    { "instrument", "instrument track", [] { return say("instrument track"); }, true, true, true },
    { "midi", "MIDI track", [] { return say("MIDI track"); }, true, false, true },
    { "sampler", "Sampler Track", [] { return say("Sampler Track"); }, true, true, true },
    { "audio", "audio track", [] { return say("audio track"); }, false, true, true },
    { "group", "group track", [] { return say("group track"); }, false, true, true },
    { "fx", "FX track", [] { return say("FX track"); }, false, true, true },
    { "vca", "VCA track", [] { return say("VCA track"); }, false, false, true },
    { "folder", "folder", [] { return say("folder"); }, false, false, false },
};

// A folder has no mixer channel to be found again by: the only one with its name.
uint64_t folderCalled(const std::string& name)
{
    uint64_t found = 0;
    for (const host::TrackNames::Row& r : host::readTrackNames().rows) {
        if (r.name != name || (r.type != std::string_view("folder") && r.type != std::string_view("instrument_stack"))) continue;
        if (found) return 0;
        found = r.track;
    }
    return found;
}

// An audio event has another id after some steps, and the one before again once they are undone.
void nowCalled(Thing& event)
{
    if (host::readEvent(event.handle)) return;
    for (const Audio::State& s : event.audio->states)
        for (uint64_t id : s.ids)
            if (host::readEvent(id)) event.handle = id;
}

// A part that cannot be read because its track shows another version. While it can be, its version is noted.
bool inOtherVersion(Thing& part)
{
    const bool read = part.kind == Thing::Kind::Event ? host::readEvent(part.handle).has_value() : host::readPart(part.handle).has_value();
    if ((read && part.heldBy) || !part.track->handle) return false;
    const std::vector<host::TrackVersion> all = host::versionsOf(part.track->handle);
    for (const host::TrackVersion& v : all) {
        if (read && v.active) part.heldBy = v.id;
        if (!read && !v.active && (v.id == part.heldBy || !part.heldBy)) return true;
    }
    return false;
}

} // namespace

SongEdit::SongEdit(uint64_t song) : song_(song), visit_(host::visit()) {}

// The core gives the project another number at every visit. That it is the task's project the book has looked at before it asks.
uint64_t SongEdit::song()
{
    if (visit_ != host::visit())
        if (const std::optional<host::Song> s = host::readSong()) {
            song_ = s->id;
            visit_ = host::visit();
        }
    return song_;
}

Words SongEdit::cannot() { return host::cannotEdit(song()); }
// What is made in it may have to go again at once, and no track can go while Cubase holds a change of the MixConsole open.
edit::Check SongEdit::open()
{
    if (host::mixPending() && ++waited_ <= kMostWaits) return { edit::Check::Verdict::Later, edit::Refusal::None, say("a change in the MixConsole is not in its history yet") };
    waited_ = 0;
    const edit::Check c = said(host::openEdit(song()));
    writing_ = c.verdict == edit::Check::Verdict::Go;
    ++opened_;
    tempoWritten = false;
    return c;
}
edit::Check SongEdit::close(const Words& name, uint64_t& row)
{
    const std::string clean = panel::cleanText(name.shown(), kMaxRow);
    const edit::Check c = said(host::closeEdit(clean.empty() ? "Cunductor" : clean, row));
    writing_ = false;
    closed_ |= c.verdict == edit::Check::Verdict::Go;
    if (!row_) row_ = row, rowVisit_ = host::visit();
    return c;
}
bool SongEdit::abort()
{
    writing_ = false;
    return host::dropEdit();
}
std::optional<bool> SongEdit::isDone() const
{
    const std::vector<host::HistoryRow> rows = row_ && rowVisit_ == host::visit() ? host::historyRows() : std::vector<host::HistoryRow>{};
    if (rows.empty()) return std::nullopt;
    const auto ours = std::find_if(rows.begin(), rows.end(), [&](const host::HistoryRow& r) { return r.id == row_; });
    return ours != rows.end() && ours->done;            // undone, and then he went on: there is no row for it any more
}
bool SongEdit::isNewest() const { return host::isNewestEdit(row_); }
bool SongEdit::stands() const
{
    if (!row_) return false;
    const std::vector<host::HistoryRow> rows = host::historyRows();
    return std::any_of(rows.begin(), rows.end(), [&](const host::HistoryRow& r) { return r.id == row_ && r.done; });
}

Meant trackMeant(const std::string& ref, TaskDraft& draft)
{
    if (ref.starts_with('$')) return named(ref, Thing::Kind::Track, draft);
    uint64_t handle = 0;
    const host::Found f = host::findTrack(ref, handle);
    if (f != host::Found::Yes) return notFound(f, Thing::Kind::Track);
    if (draft.deletedTracks.count(handle)) return deletedBefore(Thing::Kind::Track);
    ThingRef t = trackThing(handle, draft);
    return t ? Meant{ t, "", {} } : notFound(host::Found::Gone, Thing::Kind::Track);
}

namespace {

Meant anyPart(const std::string& ref, TaskDraft& draft)
{
    if (ref.starts_with('$')) return named(ref, Thing::Kind::Part, draft);
    uint64_t handle = 0;
    const host::Found f = host::findPart(ref, handle);
    if (f != host::Found::Yes) return notFound(f, Thing::Kind::Part);
    const std::optional<host::Part> part = host::readPart(handle);
    const ThingRef track = part ? trackThing(part->track, draft) : nullptr;
    if (!track) return notFound(host::Found::Gone, Thing::Kind::Part);
    if (draft.deletedParts.count(handle) || draft.deletedTracks.count(part->track)) return deletedBefore(Thing::Kind::Part);
    if (draft.hidden.count(handle)) return { nullptr, "other_version", "An earlier step of this task switches the track of this part to another version, and the part is not in that one." };
    ThingRef& t = draft.existing(Thing::Kind::Part, handle);
    if (t) return { t, "", {} };
    t = std::make_shared<Thing>();
    t->kind = Thing::Kind::Part;
    t->handle = handle;
    t->visit = host::visit();
    t->name = t->label = part->name;
    t->track = track;
    t->start = part->start;
    t->end = part->end;
    return { t, "", {} };
}

} // namespace

Meant partMeant(const std::string& ref, TaskDraft& draft)
{
    const Meant m = anyPart(ref, draft);
    if (!m.thing) return m;
    if (m.thing->over) return { nullptr, "deleted_before", std::string("An earlier step of this task ") + m.thing->over + '.' };
    if (m.thing->named.empty() || m.thing->named.back() != draft.step) m.thing->named.push_back(draft.step);
    return m;
}

bool atHand(Thing& thing)
{
    const uint64_t visit = host::visit();
    if (!thing.handle || !visit) return false;
    if (thing.visit == visit && thing.audio) nowCalled(thing);
    if (thing.visit == visit) return thing.kind == Thing::Kind::Track || !inOtherVersion(thing);
    uint64_t found = 0;
    if (thing.kind == Thing::Kind::Track) {
        found = thing.channel ? host::trackOf(thing.channel) : thing.isFolder ? folderCalled(thing.name) : 0;
        if (!found || !host::readTrack(found)) return false;
    } else if (thing.audio) {
        const Audio::State& is = thing.audio->states[thing.audio->at];
        if (!is.track || !atHand(*is.track)) return false;
        for (const host::AudioEvent& e : host::eventsOf(is.track->handle)) {
            if (std::fabs(e.start - is.is.start) >= 1e-3 || std::fabs(e.seconds() - is.is.seconds()) >= 1e-3 || !host::isCalled(e, is.is.name)) continue;
            if (found) return false;
            found = e.id;
        }
        if (!found) return false;
        thing.heldBy = 0;
        for (Audio::State& s : thing.audio->states) s.ids.clear();
    } else {
        if (!atHand(*thing.track)) return false;
        const auto same = [](double a, double b) { return std::fabs(a - b) < host::kSamePlace; };
        for (uint64_t id : host::partsOf(thing.track->handle)) {
            const std::optional<host::Part> p = host::readPart(id);
            if (!p || !same(p->start, thing.start) || !same(p->end, thing.end) || !host::isCalled(*p, thing.name)) continue;
            if (found) return false;
            found = id;
        }
        if (!found) return false;
        thing.heldBy = 0;
        thing.ours.clear();
        thing.left.clear();
        thing.before.clear();
        thing.gone.clear();
        thing.placed.clear();
        thing.playedBefore.clear();
        thing.playedLeft.clear();
    }
    thing.handle = found;
    thing.visit = visit;
    return true;
}

Words unsure(const Words& what)
{
    return shorter(what.en() + " is in the project, but it is not certain which one it is, because another audio track came in at the same moment", say("it is not certain which one {0} is", what));
}
Words notFoundAgain(const Words& what)
{
    return shorter(what.en() + " cannot be found again for certain since another project was active", say("{0} cannot be found for certain", what));
}

Words whyNotAtHand(const Thing& thing, const Words& what)
{
    if (thing.unsure) return unsure(what);
    return thing.kind != Thing::Kind::Track && thing.handle && thing.visit == host::visit() ? say("{0} is in a version of its track that is not active now", what) : notFoundAgain(what);
}

Words otherTrack(Thing& track)
{
    if (track.made) return {};
    const Words what = named(track);
    if (!atHand(track)) return notFoundAgain(what);
    const std::optional<host::Track> now = host::readTrack(track.handle);
    if (!now) return say("{0} is not in the project any more", what);
    if (now->name != track.name && (track.was.empty() || now->name != track.was)) return say("{0} is called \"{1}\" now", what, now->name);
    if (track.row && !*track.rowsMoved && now->position != track.row) return say("{0} is at another place in the track list now", what);
    return {};
}

void notePlaces(Thing& part, double start)
{
    part.placed.clear();
    for (const host::Note& n : host::notesOf(part.handle)) part.placed[n.id] = n.start - start;
}

double startNow(const Thing& part, const host::Part& now)
{
    const auto same = [](double a, double b) { return std::fabs(a - b) < host::kSamePlace; };
    if (same(now.start, part.start)) return part.start;
    // A border he has not pulled says how far the part went; without any the notes stayed where they were. Which it is they show.
    const double ways[] = { now.end - part.end, now.start - part.start, 0 };
    int as[3] = {};
    for (const host::Note& n : host::notesOf(part.handle))
        if (const auto was = part.placed.find(n.id); was != part.placed.end())
            for (int i = 0; i < 3; ++i) as[i] += same(n.start, part.start + was->second + ways[i]);
    return part.start + ways[std::max_element(as, as + 3) - as];
}

Words otherPart(Thing& part)
{
    const auto same = [](double a, double b) { return std::fabs(a - b) < host::kSamePlace; };
    const std::optional<host::Part> now = host::readPart(part.handle);
    const Words what = named(part);
    if (!now) return say("{0} is not in the project any more", what);
    if (now->track != part.track->handle) return say("{0} is on another track now", what);
    if (!host::isCalled(*now, part.name)) return say("{0} is called \"{1}\" now", what, now->name);
    if (!same(now->start, part.start) || !same(now->end, part.end)) return say("{0} was moved or resized", what);
    return otherTrack(*part.track);
}

edit::Check notYet(const Thing& track, Words what)
{
    if (track.unsure) return refuses(unsure(named(track)));
    return { edit::Check::Verdict::Later, edit::Refusal::None, std::move(what) };
}

edit::Check ready(Thing& thing, SongEdit& edit, bool locked)
{
    if (const Words why = edit.cannot(); !why.empty()) return refuses(why);
    if (!thing.handle) return notYet(thing);
    const bool isPart = thing.kind == Thing::Kind::Part, isEvent = thing.kind == Thing::Kind::Event;
    if (!atHand(thing)) return changed(whyNotAtHand(thing, named(thing)));
    if (const Words other = isPart ? otherPart(thing) : isEvent ? otherEvent(thing) : otherTrack(thing); !other.empty()) return isPart && edit.writing() && edit.tempoWritten ? refuses(movedWithTempo(false)) : changed(other);
    if (isEvent && !locked && host::readEvent(thing.handle)->locked) return refuses(say("{0} is locked in Cubase", say("the audio")));
    if (isPart && !locked && host::readPart(thing.handle)->locked) return refuses(say("{0} is locked in Cubase", say("the part")));
    return goes();
}

Words leftAlone(const Words& what, size_t n) { return n == 1 ? say("{0} was changed since and stays", what) : say("{0} were changed since and stay", what); }

Thing::Plan& planOf(Thing& part)
{
    if (!part.plan) {
        part.plan = Thing::Plan{ part.start, part.end, false, {}, part.name };
        if (part.handle) {
            part.plan->notes = host::notesOf(part.handle);
            if (const auto now = host::readPart(part.handle)) part.plan->muted = now->muted;
        }
    }
    return *part.plan;
}

Words otherBars(const std::vector<host::Bar>& read)
{
    host::Bars bars;
    const auto same = [](double a, double b) { return std::fabs(a - b) < host::kSamePlace; };
    for (const host::Bar& b : read) {
        if (b.ours && *b.ours) continue;
        const std::optional<host::Bar> now = bars.number(b.number);
        if (!now || !same(now->start, b.start) || !same(now->length, b.length) || now->beats != b.beats || now->unit != b.unit)
            return say("the bars are not where they were: the time signature has changed");
    }
    return {};
}

std::string callIt(const Json& as, const ThingRef& thing, TaskDraft& draft)
{
    if (as.isNull()) return {};
    const std::string& name = as.str();
    bool fits = name.size() >= 2 && name.size() <= 41 && name[0] == '$';
    for (size_t i = 1; i < name.size(); ++i) fits &= isalnum((unsigned char)name[i]) || name[i] == '_' || name[i] == '-';
    if (!fits) return "A name for later steps is a $ and up to 40 letters, digits, - or _, for example \"$bass\".";
    return draft.call(name, thing) ? "" : "This task gives the name \"" + name + "\" to something else already.";
}

const TrackKind* kindOf(const std::string& type)
{
    const auto k = std::find_if(std::begin(kKinds), std::end(kKinds), [&](const TrackKind& k) { return type == k.type; });
    return k == std::end(kKinds) ? nullptr : k;
}

std::string lacks(const Thing& track, const char* what)
{
    const TrackKind* k = kindOf(track.type);
    if (!k) return "This track has no " + std::string(what) + '.';
    const std::string word = k->word;
    const std::string all = (word == "instrument track" || word == "audio track" || word == "FX track" ? "An " : "A ") + word + " has no " + what;
    if (track.type == "vca") return all + ": it only moves the faders of other channels.";
    if (track.type == "folder") return all + ": it only holds other tracks. Take the tracks in it, or a group track.";
    if (track.type == "midi") return all + ": take the track of the instrument it plays.";
    return all + '.';
}

std::string typeOf(const Thing& track) { return '"' + track.name + "\" is a track of the type \"" + track.type + '"'; }

std::string whyNoChannel(const Thing& track, const char* has)
{
    return track.isFolder ? std::string("The own channel of a folder or an instrument stack cannot be reached from here: take the tracks in it.")
                          : std::string("This track has no mixer channel, so it has no ") + has + '.';
}

std::string cleanName(const Json& name)
{
    const std::string all = panel::cleanText(name.str(), 10 * kMaxName);
    return panel::cleanText(all, kMaxName) == all ? all : std::string();
}

void Since::add(const edit::Check& c)
{
    if (c.verdict != edit::Check::Verdict::Refuse) return;
    if (c.refusal == edit::Refusal::HasChanged) was(c.detail);
    else cannotTell(c.detail);
}

void Since::join(Words& all, const Words& what)
{
    if (all.en().find(what.en()) == std::string::npos) all = all.empty() ? what : say("{0}, and {1}", all, what);
}

edit::Check Since::check(bool over, std::function<std::string()> again) const
{
    if (his_.empty()) return over || unread_.empty() ? goes() : refuses(unread_);
    return withHis(over ? goes() : refuses(his_, edit::Refusal::HasChanged), { his_, {} }, std::move(again));
}

} // namespace cunductor::requests
