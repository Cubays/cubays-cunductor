// "project": the tracks of the project from a row on, with their plug-ins and where they lie.
//   args {"find":"vox","first_row":1,"max":50,"short":true}      or      {"automation":"t-..","curve":"volume","at":[9,3]}: the curves of
//   one track
#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>

#include "cunductor/audio_event.h"
#include "cunductor/host.h"
#include "cunductor/midi_out.h"
#include "cunductor/mixer.h"
#include "cunductor/modulation.h"
#include "cunductor/song_track.h"
#include "curve_read.h"
#include "list.h"
#include "messages_of.h"
#include "muted.h"
#include "patterns_read.h"
#include "pointing.h"
#include "read_replies.h"
#include "song.h"
#include "steps/midi_out_name.h"
#include "steps/names.h"
#include "steps/route.h"
#include "steps/sampler_values.h"

namespace cunductor::requests {

Json trackRow(const host::ProjectTrack& t)
{
    Json j = toJson(messageOf(t.track));
    if (t.selected) j.set("selected", true);
    if (t.plugins.instrument) j.set("instrument", toJson(messageOf(*t.plugins.instrument)));
    if (t.track.type == std::string("sampler") && t.handle)
        if (Json sampler = samplerShort(t.handle); !sampler.isNull()) j.set("sampler", std::move(sampler));
    Json inserts = Json::array();
    for (const host::Plugin& i : t.plugins.inserts) inserts.push(toJson(messageOf(i)));
    if (!t.plugins.read) j.set("inserts", Json());
    else if (!inserts.items().empty()) j.set("inserts", std::move(inserts));
    if (t.mix) {
        if (!t.mix->volume.empty()) j.set("volume", t.mix->volume);
        if (!t.mix->pan.empty()) j.set("pan", t.mix->pan);
        j.set("mute", t.mix->mute);
        if (t.mix->mutedBySolo) j.set("muted_by_solo", true);
        if (t.mix->solo) j.set("solo", true);
    }
    if (t.output) j.set("output", routeName(*t.output).en());
    Json sends = Json::array();
    for (const auto& [number, s] : t.sends) {
        Json one = Json::object().set("send", number).set("to", s.to.name).set("level", s.text).set("on", s.on);
        if (s.pre) one.set("pre", true);
        sends.push(std::move(one));
    }
    if (!sends.items().empty()) j.set("sends", std::move(sends));
    if (t.strip.eq) j.set("eq", true);
    if (t.strip.pre) j.set("pre", true);
    if (!t.strip.modules.empty()) {
        Json modules = Json::array();
        for (const std::string& name : t.strip.modules) modules.push(name);
        j.set("strip", std::move(modules));
    }
    if (!t.modulators.empty()) {
        Json modulators = Json::array();
        for (const std::string& name : t.modulators) modulators.push(name);
        j.set("modulators", std::move(modulators));
    }
    if (t.parts >= 0) j.set("parts", t.parts);
    if (t.audioEvents >= 0) j.set("audio_events", t.audioEvents);
    if (!t.handle) return j;
    if (t.parts >= 0) patternsOnto(j, t.handle);
    const std::optional<host::MidiOut> out = t.track.type == std::string("midi") ? host::readMidiOut(t.handle) : std::nullopt;
    if (out) j.set("midi_out", Json::object().set("to", portName(out->port)).set("channel", out->channel ? Json((int64_t)out->channel) : Json("any")));
    curvesOnto(j, t.handle);
    return j;
}

Json projectResult(const host::Project& p, Json tracks)
{
    Json folders = Json::array(), rack = Json::array();
    for (const host::Track& t : p.instead) tracks.push(toJson(messageOf(t)));
    for (const host::Track& t : p.folders) folders.push(toJson(messageOf(t)));
    for (const host::Plugin& i : p.rack) rack.push(toJson(messageOf(i)));
    Json out = Json::object().set("project_name", p.name).set("listed_tracks", p.listedTracks).set("matching", p.matching);
    if (p.outOfSight) out.set("out_of_sight", p.outOfSight);
    if (p.song) out.set("time", timeResult(*p.song));
    out.set("next_row", p.nextRow ? Json(p.nextRow) : Json()).set("tracks", std::move(tracks));
    if (!p.folders.empty()) out.set("folders", std::move(folders));
    if (!p.rack.empty()) out.set("rack_instruments", std::move(rack));
    return out;
}

namespace {

// What finds a track again and no more, for a client that wants the ids.
Json shortRow(const host::Track& t)
{
    Json j = Json::object().set("id", t.id).set("name", t.name).set("type", t.type);
    return t.folder.empty() ? j : j.set("folder", t.folder);
}
Json shortRows(const std::vector<host::Track>& all)
{
    Json rows = Json::array();
    for (const host::Track& t : all) rows.push(shortRow(t));
    return rows;
}

// The rows of an answer. The mute of a track that Cubase has muted along with its group or output is not said on each of them.
struct Rows {
    Json all = Json::array();
    std::vector<std::pair<std::string, int64_t>> mutedWith;        // the group or output, and how many rows

    void add(const host::ProjectTrack& t)
    {
        Json row = trackRow(t);
        const std::string with = row["mute"].boolOr(false) && t.handle ? mutedAlongWith(host::channelOf(t.handle)) : std::string();
        if (with.empty()) return all.push(std::move(row)), void();
        Json rest = Json::object();
        for (const Json::Member& m : row.members())
            if (m.first != "mute") rest.set(m.first, m.second);
        all.push(std::move(rest));
        const auto there = std::find_if(mutedWith.begin(), mutedWith.end(), [&](const auto& w) { return w.first == with; });
        if (there == mutedWith.end()) mutedWith.push_back({ with, 1 });
        else ++there->second;
    }
};

// The curves of one track.
Reply automation(const std::string& id, const std::string& curve, const Json& place)
{
    uint64_t handle = 0;
    if (const host::Found f = host::findTrack(id, handle); f != host::Found::Yes)
        return Reply::refused(f == host::Found::OldId ? code::oldId : f == host::Found::UnknownId ? code::unknownId : code::gone);
    if (const std::string why = host::automationMissing(); !why.empty())
        return Reply::good(Json::object().set("cannot_read", "unavailable").set("why", "Automation cannot be read here: " + why + '.'));
    const std::optional<host::Track> t = host::readTrack(handle);
    host::Bars bars;
    std::optional<double> at;
    if (!place.isNull()) {
        double found = 0;
        const std::string why = place.items().size() == 2 ? readPlace(place.items()[0], place.items()[1], bars, found) : "\"at\" is [bar, beat]";
        if (!why.empty()) return Reply::good(Json::object().set("cannot_read", "bad_request").set("why", why + '.'));
        at = found;
    }
    Json out = automationRead(handle, t && std::string(t->type) == "midi", curve, bars, at);
    out.set("automation_of", t ? toJson(messageOf(*t)) : Json());
    return Reply::good(std::move(out));
}

} // namespace

Work project(const Request& r)
{
    if (const std::string id = r.args["automation"].str(); !id.empty()) return inOneTurn(automation(id, r.args["curve"].str(), r.args["at"]));
    host::ProjectQuery q;
    q.find = r.args["find"].str();
    q.firstRow = (int)std::clamp<int64_t>(r.args["first_row"].intOr(1), 1, 1000000);
    const bool brief = r.args["short"].boolOr(false);
    q.max = (int)std::clamp<int64_t>(r.args["max"].intOr(brief ? 200 : q.max), 1, 200);
    const auto rows = std::make_shared<Rows>();
    struct Time {
        int turns = 0;
        double all = 0, longest = 0;        // ms
    };
    return [rows, brief, reader = host::ProjectReader(std::move(q), [rows, brief](const host::ProjectTrack& t) { brief ? (void)rows->all.push(shortRow(t.track)) : rows->add(t); }), time = Time()]() mutable -> std::optional<Reply> {
        const auto from = std::chrono::steady_clock::now();
        const host::Turn t = reader.turn();
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
        time = { time.turns + 1, time.all + ms, std::max(time.longest, ms) };
        if (t == host::Turn::Again) return std::nullopt;
        const host::Project& p = reader.result();
        host::log("project: " + (t == host::Turn::Done ? std::to_string(p.tracks.size()) + " of " + std::to_string(p.listedTracks) + " track(s)" : refusalOf(t)) +
                  " in " + std::to_string(time.turns) + " turn(s), " + std::to_string((int)std::lround(time.all)) + " ms, the longest " + std::to_string((int)std::lround(time.longest)) + " ms");
        if (t != host::Turn::Done) return Reply::refused(refusalOf(t));
        if (brief && p.song && p.listedTracks) {
            for (const host::Track& t : p.instead) rows->all.push(shortRow(t));
            Json out = Json::object().set("project_name", p.name).set("listed_tracks", p.listedTracks).set("matching", p.matching).set("next_row", p.nextRow ? Json(p.nextRow) : Json()).set("tracks", std::move(rows->all));
            if (!p.folders.empty()) out.set("folders", shortRows(p.folders));
            return Reply::good(std::move(out));
        }
        Json out = projectResult(p, std::move(rows->all));
        Json mutedWith = Json::array();
        for (const auto& [name, tracks] : rows->mutedWith) mutedWith.push(Json::object().set("name", name).set("tracks", tracks));
        if (!mutedWith.items().empty()) out.set("muted_with", std::move(mutedWith));
        Json outputs = Json::array();
        for (const std::string& name : mutedOutputs()) outputs.push(name);
        if (!outputs.items().empty()) out.set("muted_outputs", std::move(outputs));     // nothing is heard through these
        host::Bars bars;
        if (Json sections = sectionsResult(host::readMarkers(), bars); !sections.items().empty()) out.set("sections", std::move(sections));
        if (!host::mixerMissing().empty()) out.set("mixer", false);
        if (!host::chainMissing().empty()) out.set("chain", false);
        if (!host::stripMissing().empty()) out.set("strip", false);
        if (!host::modulatorsMissing().empty()) out.set("modulators", false);
        if (!host::audioMissing().empty()) out.set("audio", false);
        if (!host::patternsMissing().empty()) out.set("patterns", false);
        return Reply::good(std::move(out));
    };
}

} // namespace cunductor::requests
