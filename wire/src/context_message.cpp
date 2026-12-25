#include "cunductor/context_message.h"

namespace cunductor {
namespace {

template <class T>
Json listOf(const std::vector<T>& items)
{
    Json a = Json::array();
    for (const T& t : items) a.push(toJson(t));
    return a;
}

bool fromJson(const Json& j, TrackMessage& out)
{
    if (!j["id"].isString() || !j["name"].isString() || !j["type"].isString()) return false;
    out.id = j["id"].str();
    out.name = j["name"].str();
    out.type = j["type"].str();
    out.position = (int)j["position"].intOr(0);
    out.enabled = j["enabled"].boolOr(true);
    out.number = (int)j["number"].intOr(0);
    out.folder = j["folder"].str();
    out.hidden = j["hidden"].boolOr(false);
    out.inClosedFolder = j["in_closed_folder"].boolOr(false);
    out.isFolder = j.has("closed");
    out.closed = j["closed"].boolOr(false);
    out.holds = (int)j["tracks_in_it"].intOr(0);
    out.upper = j["upper_part"].boolOr(false);
    for (const Json& l : j["plays"].items()) out.plays.push_back({ l["id"].str(), l["name"].str(), l["on"].boolOr(true) });
    return true;
}

bool fromJson(const Json& j, PluginMessage& out)
{
    if (!j["name"].isString()) return false;
    out.id = j["id"].str();
    out.name = j["name"].str();
    out.slot = (int)j["slot"].intOr(0);
    out.active = j["active"].boolOr(true);
    out.bypassed = j["bypassed"].boolOr(false);
    return true;
}

bool fromJson(const Json& j, PartMessage& out)
{
    if (!j["id"].isString()) return false;
    out.id = j["id"].str();
    out.name = j["name"].str();
    out.track = j["track"].str();
    return true;
}

template <class T>
bool readList(const Json& j, std::vector<T>& out)
{
    if (!j.isArray()) return false;
    for (const Json& item : j.items()) {
        T t;
        if (!fromJson(item, t)) return false;
        out.push_back(std::move(t));
    }
    return true;
}

} // namespace

Json toJson(const HelloMessage& m)
{
    return Json::object().set("project_name", m.projectName);
}

Json toJson(const TrackMessage& m)
{
    Json j = Json::object();
    j.set("id", m.id).set("name", m.name).set("type", m.type);
    if (m.number) j.set("number", m.number);
    j.set("position", m.position ? Json(m.position) : Json());
    j.set("enabled", m.enabled);
    if (!m.folder.empty()) j.set("folder", m.folder);
    if (m.hidden) j.set("hidden", true);
    if (m.inClosedFolder) j.set("in_closed_folder", true);
    if (m.isFolder) j.set("closed", m.closed).set("tracks_in_it", m.holds);
    if (m.upper) j.set("upper_part", true);
    if (m.type == "instrument_stack") {
        Json plays = Json::array();
        for (const TrackMessage::Layer& l : m.plays) {
            Json one = Json::object().set("id", l.id).set("name", l.name);
            if (!l.on) one.set("on", false);
            plays.push(std::move(one));
        }
        j.set("plays", std::move(plays));
    }
    return j;
}

Json toJson(const PluginMessage& m)
{
    Json j = Json::object().set("id", m.id.empty() ? Json() : Json(m.id));
    if (m.slot) j.set("slot", m.slot);
    j.set("name", m.name);
    if (m.slot) j.set("active", m.active).set("bypassed", m.bypassed);
    return j;
}

Json toJson(const PartMessage& m) { return Json::object().set("id", m.id).set("name", m.name).set("track", m.track); }

Json toJson(const ContextMessage& m)
{
    Json j = Json::object();
    j.set("selection", m.selection).set("project_name", m.projectName);
    j.set("listed_tracks", m.listedTracks).set("selected_count", m.selectedCount);
    j.set("selected", listOf(m.selected));
    if (m.instrument) j.set("instrument", toJson(*m.instrument));
    j.set("inserts", listOf(m.inserts));
    if (m.pointing.isObject()) j.set("pointing", m.pointing);
    if (m.selectedParts) j.set("selected_part_count", m.selectedParts).set("selected_parts", listOf(m.parts));
    if (m.selectedEvents) j.set("selected_audio_count", m.selectedEvents).set("selected_audio", listOf(m.events));
    return j;
}

bool fromJson(const Json& j, HelloMessage& out)
{
    if (!j["project_name"].isString()) return false;
    out.projectName = j["project_name"].str();
    return true;
}

bool fromJson(const Json& j, ContextMessage& out)
{
    if (!j["selection"].isString()) return false;
    out.selection = j["selection"].str();
    out.projectName = j["project_name"].str();
    out.listedTracks = (int)j["listed_tracks"].intOr(0);
    out.selectedCount = (int)j["selected_count"].intOr(0);
    out.pointing = j["pointing"];
    if (j.has("instrument") && !fromJson(j["instrument"], out.instrument.emplace())) return false;
    out.selectedParts = (int)j["selected_part_count"].intOr(0);
    if (out.selectedParts && !readList(j["selected_parts"], out.parts)) return false;
    out.selectedEvents = (int)j["selected_audio_count"].intOr(0);
    if (out.selectedEvents && !readList(j["selected_audio"], out.events)) return false;
    return readList(j["selected"], out.selected) && readList(j["inserts"], out.inserts);
}

} // namespace cunductor
