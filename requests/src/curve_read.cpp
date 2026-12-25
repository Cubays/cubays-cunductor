#include "curve_read.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

#include "cunductor/controllers.h"
#include "curve_values.h"

namespace cunductor::requests {
namespace {

using host::ControllerKind;
using host::CurveKind;

void sayMoved(Json& out, const char* key)
{
    const Json& v = out[key];
    if (!v.isNull()) out.set(key, movedText(v.isString() ? v.str() : v.dump()));
}

// Onto the value of a project row that `t` is the curve of.
void sayMovedInRow(Json& row, const host::CurveTarget& t)
{
    if (t.kind == CurveKind::Volume) sayMoved(row, "volume");
    if (t.kind == CurveKind::Pan) sayMoved(row, "pan");
    if (t.kind == CurveKind::Mute) sayMoved(row, "mute");
    if ((t.kind != CurveKind::SendLevel && t.kind != CurveKind::SendOn) || !row.has("sends")) return;
    Json sends = Json::array();
    for (const Json& s : row["sends"].items()) {
        Json one = s;
        if (one["send"].intOr(0) == t.send + 1) sayMoved(one, t.kind == CurveKind::SendLevel ? "level" : "on");
        sends.push(std::move(one));
    }
    row.set("sends", std::move(sends));
}

Json controllerWord(ControllerKind kind, int number)
{
    switch (kind) {
    case ControllerKind::Cc: return Json(number);
    case ControllerKind::PitchBend: return Json("pitch_bend");
    case ControllerKind::Aftertouch: return Json("aftertouch");
    case ControllerKind::PolyPressure: return Json("poly_pressure");
    case ControllerKind::Program: break;
    }
    return Json("program_change");
}
double lengthOfSong()
{
    const std::optional<host::Song> song = host::readSong();
    return song ? song->length : 0;
}

void describe(Json& out, const CurveName& curve, const host::CurveTarget& target, host::Bars& bars, bool list)
{
    const CurveValue& v = curve.value;
    describeCurve(out, host::curvePoints(target, 0, lengthOfSong()), bars, [&](double norm) { return v.json(v.fromNorm(target, norm)); }, list);
}

} // namespace

Json controllersRead(uint64_t part, double from, double to, const Json& wanted, host::Bars& bars)
{
    // By kind, number and channel: the points of the range, and the ones next to it on both sides.
    std::map<std::tuple<int, int, int>, std::vector<host::CurvePoint>> lanes;
    std::map<std::tuple<int, int, int>, std::pair<std::optional<host::CurvePoint>, std::optional<host::CurvePoint>>> around;
    for (const host::Controller& c : host::controllersOf(part)) {        // from the left
        const std::tuple<int, int, int> which{ (int)c.kind, c.number, c.channel };
        if (c.point.at < from - host::kSamePlace) around[which].first = c.point;
        else if (c.point.at < to - host::kSamePlace) lanes[which].push_back(c.point);
        else if (const auto in = lanes.find(which); in != lanes.end() && c.point.at < to + host::kSamePlace && in->second.back().go != host::Go::Step)
            in->second.push_back(c.point);      // a ramp that ends where the range does, as at a part's end
        else if (!around[which].second) around[which].second = c.point;
    }
    // A ramp from before the range to behind it moves the value there although it has no point in it.
    for (const auto& [which, ends] : around)
        if (ends.first && ends.second && ends.first->go != host::Go::Step) lanes.try_emplace(which);
    if (lanes.empty()) return {};
    Json out = Json::array();
    for (const auto& [which, points] : lanes) {
        const auto [k, number, channel] = which;
        const auto kind = (ControllerKind)k;
        const Json word = controllerWord(kind, number);
        Json j = Json::object().set("controller", word).set("name", curves::controllerName(kind, number));
        if (channel) j.set("channel", channel + 1);
        const bool list = wanted.isInt() ? word.isInt() && wanted.intOr(0) == number : !wanted.str().empty() && wanted.str() == word.str();
        if (points.empty()) {
            Json both = Json::array();
            for (const std::optional<host::CurvePoint>& end : { around[which].first, around[which].second })
                if (const auto bar = bars.around(end->at))
                    both.push(Json::array().push(bar->number).push(std::round(std::max(1.0, bar->beatAt(end->at)) * 1e4) / 1e4).push(controllerValue(kind, end->value)));
            j.set("points", 0).set("runs_through", std::move(both));
        } else {
            describeCurve(j, points, bars, [kind = kind](double exact) { return controllerValue(kind, exact); }, list);
        }
        out.push(std::move(j));
    }
    return out;
}

std::string movedText(const std::string& text) { return text + " at the cursor (a curve moves it)"; }

bool curveMoves(const host::CurveTarget& target)
{
    const std::optional<host::Lane> lane = host::readLane(target);
    return lane && lane->points && lane->readOn && !lane->muted;
}

void curvesOnto(Json& row, uint64_t track)
{
    Json names = Json::array();
    for (const host::CurveTarget& t : host::curvesOf(track)) {
        names.push(curveName(t));
        if (curveMoves(t)) sayMovedInRow(row, t);
    }
    if (!names.items().empty()) row.set("automation", std::move(names));
}

void curvesOntoParameters(Json& reply, const std::string& plugin)
{
    host::CurveTarget target{ CurveKind::Parameter };
    Json list = Json::array();
    for (const Json& p : reply["parameters"].items()) {
        target.param = (uint32_t)p["id"].intOr(0);
        if (host::ParameterPlace place; !target.device && host::findParameter(plugin, target.param, place) == host::Found::Yes) target.device = place.plugin;
        if (!target.device || !curveMoves(target)) {
            list.push(p);
            continue;
        }
        Json moved = Json::object();         // the number 0..1 says it by its key
        for (const auto& [key, v] : p.members()) moved.set(key == "value" ? "value_at_cursor" : key, v);
        sayMoved(moved, "text");
        list.push(std::move(moved));
    }
    reply.set("parameters", std::move(list));
}

Json automationRead(uint64_t track, bool midi, const std::string& curve, host::Bars& bars, std::optional<double> at)
{
    int others = 0;
    Json list = Json::array();
    for (const host::CurveTarget& t : host::curvesOf(track, &others)) {
        const std::optional<CurveName> c = curveNamed(t, midi);
        if (!c) continue;
        Json j = Json::object().set("curve", c->name);
        if (c->value.parameter) j.set("name", c->value.parameter->paramName + " of " + c->value.parameter->pluginName);
        describe(j, *c, t, bars, c->name == curve);
        if (const std::optional<double> v = at ? host::curveValue(t, *at) : std::nullopt) j.set("value_at", c->value.json(c->value.fromNorm(t, *v)));
        if (const std::optional<host::Lane> lane = host::readLane(t)) {
            j.set("read_on", lane->readOn);
            if (lane->muted) j.set("lane_muted", true);
        }
        list.push(std::move(j));
    }
    Json out = Json::object().set("curves", std::move(list));
    if (others) out.set("other_curves", others);
    return out;
}

Json parameterCurve(const host::ParameterPlace& place, host::Bars& bars)
{
    CurveName c;
    c.value.target.kind = host::CurveKind::Parameter;
    c.value.target.device = place.plugin;
    c.value.target.param = place.param;
    c.value.parameter = place;
    if (host::curvePoints(c.value.target, 0, lengthOfSong()).empty()) return {};
    Json out = Json::object();
    describe(out, c, c.value.target, bars, true);
    return out;
}

} // namespace cunductor::requests
