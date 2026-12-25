// {"kind":"track.delete","track":"t-.."}: with all that is on it
#include <algorithm>

#include "cunductor/automation.h"
#include "cunductor/audio_event.h"
#include "cunductor/counted.h"
#include "cunductor/mixer.h"
#include "cunductor/routing.h"
#include "cunductor/texts.h"
#include "cunductor/song_part.h"
#include "cunductor/song_track.h"
#include "cunductor/track_version.h"
#include "list.h"
#include "names.h"
#include "old_and_new.h"
#include "track_switches.h"

namespace cunductor::requests {
namespace {

constexpr size_t kNamed = 6;        // in one sentence
constexpr size_t kMostListed = 40;  // in one answer

// "instrument track, 2 parts, Vital, Plain EQ, 1 automation curve"
Words whatIsOnIt(const Thing& t)
{
    Words all = kindOf(t.type)->shown();
    const auto add = [&](const Words& what) { all = say(texts::kPair, all, what); };
    if (host::holdsParts(t.handle) == host::Holds::Parts) add(plural((int64_t)host::partsOf(t.handle).size(), say("part")));
    if (t.type == "audio") {
        const size_t n = host::eventsOf(t.handle).size();
        add(host::audioMissing().empty() ? plural((int64_t)n, say("audio event")) : say("the audio on it"));
    }
    if (const size_t n = host::versionsOf(t.handle).size(); n > 1) add(plural((int64_t)n, say("track version")));
    const host::TrackPlugins plugins = host::pluginsOf(t.handle);
    if (plugins.instrument) add(plugins.instrument->name);
    std::vector<Words> effects;
    for (const host::Plugin& p : plugins.inserts) effects.push_back(p.name);
    if (!effects.empty()) add(listOf(effects, kNamed));
    int64_t sends = 0;
    const uint64_t channel = host::channelOf(t.handle);
    for (int i = 0, n = host::sendCount(channel); i < n; ++i)
        if (const auto s = host::readSend(channel, i)) sends += s->to.kind != host::Destination::Kind::None;
    if (sends) add(plural(sends, say("send")));
    int others = 0;
    if (const size_t n = host::curvesOf(t.handle, &others).size() + (size_t)std::max(others, 0)) add(plural((int64_t)n, say("automation curve")));
    return all;
}

// What other tracks lose with it, for him and for the client.
struct Others {
    std::vector<Words> outputs, sends, moved;       // by name
    Json notes;
    std::string wrongOrder;         // one that an earlier step deletes plays into it
};
Others othersOf(const Thing& t, TaskDraft& draft)
{
    Others o;
    Json outputs = Json::array(), sends = Json::array(), moved = Json::array();
    const auto one = [&](uint64_t track, const Words& label) { return Json::object().set("name", label.en()).set("id", host::trackId(track)); };
    const auto put = [](Json& list, Json j) { if (list.items().size() < kMostListed) list.push(std::move(j)); };
    const uint64_t channel = host::channelOf(t.handle);
    for (const host::Into& i : host::goingInto(channel)) {
        const Words label = trackLabel(i.name, draft.tracks().spot(i.track));
        if (draft.deletedTracks.count(i.track)) {
            if (i.send < 0 && o.wrongOrder.empty()) o.wrongOrder = label;
            continue;
        }
        // An earlier step sends it elsewhere.
        const ThingRef from = draft.existing(Thing::Kind::Track, i.track);
        if (from && draft.claimed((i.send < 0 ? "output " : "send " + std::to_string(i.send) + ' ') + keyOf(from))) continue;
        (i.send < 0 ? o.outputs : o.sends).push_back(label);
        put(i.send < 0 ? outputs : sends, i.send < 0 ? one(i.track, label) : one(i.track, label).set("send", (int64_t)i.send + 1));
    }
    if (t.type == "vca")
        for (const uint64_t id : host::takesAlong(channel, host::MixValue::Volume))
            if (const uint64_t track = host::trackOf(id)) {
                const std::optional<host::Track> other = host::readTrack(track);
                const Words label = other ? trackLabel(other->name, draft.tracks().spot(track)) : Words(host::channelName(id));
                o.moved.push_back(label);
                put(moved, one(track, label));
            }
    if (!o.outputs.empty() || !o.sends.empty() || !o.moved.empty()) o.notes = Json::object();
    if (!o.outputs.empty()) o.notes.set("was_output_of", std::move(outputs));
    if (!o.sends.empty()) o.notes.set("was_sent_from", std::move(sends));
    if (!o.moved.empty()) o.notes.set("moved_channels", std::move(moved));
    return o;
}

} // namespace

MadeStep trackDelete(const Json& args, TaskDraft& draft)
{
    if (!draft.song()) return noStep("unavailable", "Tracks cannot be deleted here: " + host::arrangeMissing() + '.');
    const Meant track = trackMeant(args["track"].str(), draft);
    if (!track.thing) return noStep(track.reason, track.why);
    const ThingRef& t = track.thing;
    if (t->made) return noStep("made_here", "This task makes that track itself: leave out the step that makes it.");
    if (!kindOf(t->type)) return noStep("wrong_kind", typeOf(*t) + ", which cannot be deleted here. MIDI, instrument, sampler, audio, group, FX and VCA tracks and empty folders can.");
    if (t->isFolder)
        if (const std::vector<std::string> inside = namesInside(t, draft); !inside.empty())
            return noStep("not_empty", "There are tracks in this folder: " + listOf({ inside.begin(), inside.end() }, kNamed).en() + ". Move them out first (track.move with \"folder\": \"none\"), or delete them with steps before this one.");
    Others others = othersOf(*t, draft);
    if (!others.wrongOrder.empty())
        return noStep("wrong_order", "\"" + others.wrongOrder + "\", which an earlier step deletes, plays into this track. Delete this one before it: else Cubase's Undo would bring it back with another output.");

    edit::Description d;
    d.action = edit::Action::Delete;
    d.replaces = true;
    d.noun = say("track");
    d.target = { t->label };
    d.title = t->isFolder ? say("Delete folder {0}", t->label) : say("Delete track {0}", t->label);
    d.old.text = whatIsOnIt(*t);
    if (!others.outputs.empty()) follow(d.warning, say("Without an output then: {0}.", listOf(others.outputs, kNamed)));
    if (!others.sends.empty()) follow(d.warning, say("Without this send then: {0}.", listOf(others.sends, kNamed)));
    if (!others.moved.empty()) follow(d.warning, say("No longer moved by this VCA: {0}.", listOf(others.moved, kNamed)));
    d.note = say("Put back only as the newest change");
    draft.deletedTracks.insert(t->handle);
    takeOutOfOrder(t->handle, draft);

    Deleted gone;
    gone.thing = t;
    gone.shown = std::move(d);
    gone.remove = [t] { return host::deleteTrack(t->handle); };
    gone.gone = [t] { return host::holdsParts(t->handle) == host::Holds::Gone; };
    const auto switches = std::make_shared<TrackSwitches>();
    gone.note = [t, switches] { switches->note(t->handle); };
    gone.setAgain = [t, switches] { return switches->setAgain(t->handle); };
    gone.missing = [t, switches] { return switches->missing(t->handle, t->label); };
    MadeStep made{ deletion(std::move(gone), draft.edit()), {}, {}, {}, {}, {}, {} };
    made.notes = std::move(others.notes);
    return made;
}

} // namespace cunductor::requests
