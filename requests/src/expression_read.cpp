#include "expression_read.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "curve_values.h"
#include "expression_values.h"
#include "steps/how_played.h"
#include "steps/names.h"

namespace cunductor::requests {
namespace {

constexpr size_t kMostPoints = 16;          // of one curve; lines count as their two ends

double rounded(double v) { return std::round(v * 1e4) / 1e4; }
Json groupOf(const host::Articulation& a) { return a.groupName.empty() ? Json((int64_t)a.mark.group + 1) : Json(a.groupName); }

} // namespace

Json expressionRead(uint64_t track, const std::vector<host::Expression>& offered, bool slots)
{
    if (const std::string why = host::expressionMissing(); !why.empty()) return Json::object().set("cannot_read", why);
    Json out = Json::object();
    const std::optional<std::string> map = host::mapOfTrack(track);
    out.set("map", map ? Json(*map) : Json());
    if (map) {
        const std::vector<host::Articulation> all = host::articulationsOf(*map);
        Json list = Json::array();
        for (const host::Articulation& a : all) {
            Json one = Json::object().set("name", a.mark.name).set("for", a.direction ? "range" : "notes").set("group", groupOf(a));
            if (!a.text.empty() && a.text != a.mark.name) one.set("text", a.text);
            list.push(std::move(one));
        }
        out.set("articulations", std::move(list));
        if (slots) {
            Json sent = Json::array();
            for (const host::MapSlot& s : host::slotsOf(*map)) {
                Json one = Json::object().set("name", s.name), names = Json::array(), messages = Json::array();
                for (const int n : s.articulations)
                    if (n >= 0 && (size_t)n < all.size()) names.push(all[(size_t)n].mark.name);
                for (const std::vector<int>& m : s.messages) messages.push(Json::array().push(m[0]).push(m[1]).push(m[2]));
                one.set("articulations", std::move(names));
                if (s.key >= 0) one.set(s.keyIsProgram ? "remote_program" : "remote_key", s.key);
                if (!messages.items().empty()) one.set("messages", std::move(messages));
                sent.push(std::move(one));
            }
            out.set("slots", std::move(sent));
        }
    }
    Json own = Json::array();
    for (const host::Expression& e : offered) own.push(Json::object().set("name", e.name).set("values", expressionValue(e.key, offered).range()));
    out.set("expressions", std::move(own));
    Json maps = Json::array();
    for (const std::string& m : host::mapNames()) maps.push(m);
    return out.set("maps", std::move(maps));
}

Json rangesRead(uint64_t part, host::Bars& bars)
{
    const std::optional<host::Part> p = host::readPart(part);
    const std::optional<std::string> map = p ? host::mapOfTrack(p->track) : std::nullopt;
    if (!map) return {};
    std::set<int> groups;
    for (const host::Articulation& a : host::articulationsOf(*map))
        if (a.direction) groups.insert(a.mark.group);
    Json out = Json::array();
    for (const int g : groups) {
        const std::vector<host::Held> held = host::heldIn(part, g, p->start, p->end);
        for (size_t i = 0; i < held.size(); ++i)
            if (!held[i].name.empty())
                out.push(Json::object().set("articulation", held[i].name).set("from", placeOf(held[i].at, bars)).set("to", placeOf(i + 1 < held.size() ? held[i + 1].at : p->end, bars)));
    }
    return out.items().empty() ? Json() : out;
}

Json playedRead(uint64_t part, const std::vector<host::Note>& notes, const std::vector<host::Expression>& offered, host::Bars& bars)
{
    const std::vector<std::optional<host::Played>> all = host::played(part, idsOf(notes));
    Json out = Json::array();
    for (size_t i = 0; i < notes.size(); ++i) {
        if (!all[i] || (all[i]->curves.empty() && all[i]->marks.empty())) continue;
        const std::optional<host::Bar> bar = bars.around(notes[i].start);
        if (!bar) continue;
        Json one = Json::object().set("note", Json::array().push(notes[i].pitch).push(bar->number).push(rounded(std::max(1.0, bar->beatAt(notes[i].start)))));
        if (!all[i]->marks.empty()) {
            Json names = Json::array();
            for (const host::Mark& m : all[i]->marks) names.push(m.name);
            one.set("articulations", std::move(names));
        }
        if (!all[i]->curves.empty()) {
            Json curves = Json::array();
            for (const host::ExpressionCurve& c : all[i]->curves) {
                const ExpressionValue value = expressionValue(c.key, offered);
                const std::vector<host::ExpressionPoint> points = simplified(c.points);
                // Behind the end of the note, in its release part, a share of the note says nothing.
                const bool beats = !points.empty() && points.back().at > notes[i].length + host::kSamePlace;
                Json j = Json::object().set("expression", value.name).set("points", expressionPoints(points, value, beats ? 4.0 / bar->unit : notes[i].length, kMostPoints));
                if (beats) j.set("in", "beats");
                if (points.size() > kMostPoints) j.set("thinned_from", (int64_t)points.size());
                curves.push(std::move(j));
            }
            one.set("curves", std::move(curves));
        }
        if (all[i]->release > 2e-3) one.set("release", rounded(all[i]->release * bar->unit / 4));
        out.push(std::move(one));
    }
    return out.items().empty() ? Json() : out;
}

} // namespace cunductor::requests
