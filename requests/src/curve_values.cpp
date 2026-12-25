#include "curve_values.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "cunductor/texts.h"
#include "cunductor/mixer.h"
#include "cunductor/plugin_state.h"

namespace cunductor::requests {
namespace {

using host::CurveKind;
using host::MixValue;

constexpr size_t kMostListed = 200;
constexpr double kMidiVolumeOff = -1, kMidiPanOff = -64;       // the track sends none

bool isSwitch(CurveKind k) { return k == CurveKind::Mute || k == CurveKind::SendOn; }
bool isLevel(CurveKind k) { return k == CurveKind::Volume || k == CurveKind::SendLevel; }
double midiOff(CurveKind k) { return k == CurveKind::Volume ? kMidiVolumeOff : kMidiPanOff; }
double rounded(double v, double perUnit) { return std::round(v * perUnit) / perUnit; }

std::optional<double> whole(const std::string& text)
{
    char* end = nullptr;
    const double v = std::strtod(text.c_str(), &end);
    return end != text.c_str() && !*end && v == std::floor(v) ? std::optional(v) : std::nullopt;
}

} // namespace

std::string CurveValue::read(const Json& j, double& out) const
{
    const CurveKind kind = target.kind;
    if (isSwitch(kind)) {
        if (!j.isBool()) return "it is true or false";
        out = j.boolOr(false) ? 1 : 0;
        return {};
    }
    if (kind == CurveKind::Parameter) {
        if (j.isString()) {
            const host::TextValue v = host::valueForText(*parameter, j.str());
            if (!v.value) {
                std::string some;
                for (size_t i = 0; i < v.choices.size() && i < 8; ++i) some += (i ? ", " : "") + v.choices[i].second;
                return "the plug-in does not show " + j.dump() + (some.empty() ? "" : "; it shows for example " + some);
            }
            out = *v.value;
        } else if (j.isNumber() && j.numberOr(-1) >= 0 && j.numberOr(-1) <= 1) {
            out = parameter->steps > 0 ? std::round(j.numberOr(0) * parameter->steps) / parameter->steps : j.numberOr(0);
        } else {
            return "it is the text the plug-in shows, or a number from 0 to 1";
        }
        return {};
    }
    if (midi) {
        if (j.str() == "off") return out = midiOff(kind), std::string();
        const int low = kind == CurveKind::Volume ? 0 : -63, high = kind == CurveKind::Volume ? 127 : 63;
        const std::optional<double> v = j.isNumber() ? std::optional(j.numberOr(0)) : whole(j.str());
        if (!v || *v != std::floor(*v) || *v < low || *v > high)
            return "of a MIDI track it is a whole number from " + std::to_string(low) + " to " + std::to_string(high) + " or \"off\", there is no dB";
        out = *v;
        return {};
    }
    const bool level = isLevel(kind);
    std::optional<double> v;
    if (j.isNumber()) v = j.numberOr(0);
    else if (j.isString() && !j.str().empty()) v = host::mixFromText(speaks, level ? MixValue::Volume : MixValue::Pan, j.str());
    const bool fits = v && (level ? *v == kSilence || (*v >= -120 && *v <= max + 0.005) : *v >= -100 && *v <= 100);
    if (!fits) return level ? "it is dB, a number up to " + text(max) + " or \"-oo\"" : "it is \"L20\", \"C\", \"R20\" or a number from -100 to 100";
    out = *v;
    return {};
}

Words CurveValue::text(double v) const
{
    const CurveKind kind = target.kind;
    if (kind == CurveKind::Mute) return v >= 0.5 ? say("muted") : say("not muted");
    if (kind == CurveKind::SendOn) return v >= 0.5 ? say("on") : say("off");
    if (kind == CurveKind::Parameter) return host::parameterText(*parameter, v);
    if (midi) return v == midiOff(kind) ? say("off") : Words(std::to_string((int)v));
    std::string s = speaks ? host::mixText(speaks, isLevel(kind) ? MixValue::Volume : MixValue::Pan, v) : std::string();
    if (s.empty()) {
        char number[32];
        snprintf(number, sizeof number, isLevel(kind) ? "%g dB" : "%g", rounded(v, 100));
        s = number;
    }
    return s;
}

Json CurveValue::json(double v) const
{
    const CurveKind kind = target.kind;
    if (isSwitch(kind)) return Json(v >= 0.5);
    if (kind == CurveKind::Parameter) return Json(text(v));
    if (midi) return v == midiOff(kind) ? Json("off") : Json((int64_t)v);
    if (isLevel(kind)) return v <= kSilence ? Json("-oo") : Json(rounded(v, 10));
    return Json(rounded(v, 10));
}

std::optional<double> CurveValue::toNorm(const host::CurveTarget& on, double v) const
{
    switch (on.kind) {
    case CurveKind::Volume: return midi ? std::optional((v + 1) / 128) : host::normOfDb(on, v);
    case CurveKind::SendLevel: return host::normOfDb(on, v);
    case CurveKind::Pan: return midi ? (v + 64) / 127 : 0.5 + v / 200;
    default: return v;
    }
}

double CurveValue::fromNorm(const host::CurveTarget& on, double norm) const
{
    switch (on.kind) {
    case CurveKind::Volume: return midi ? std::round(norm * 128 - 1) : host::dbOfNorm(on, norm).value_or(kSilence);
    case CurveKind::SendLevel: return host::dbOfNorm(on, norm).value_or(kSilence);
    case CurveKind::Pan: return midi ? std::round(norm * 127 - 64) : rounded((norm - 0.5) * 200, 100);
    case CurveKind::Mute:
    case CurveKind::SendOn: return norm >= 0.5 ? 1 : 0;
    default: return norm;
    }
}

std::vector<curves::Shown> CurveValue::shown(const std::vector<host::CurvePoint>& points, const host::CurveTarget& on) const
{
    std::vector<curves::Shown> out;
    out.reserve(points.size());
    // Thousands of points are not all asked for their text: only the ends and the extremes are read then.
    std::vector<size_t> read = curves::thinned(points, kMostListed);
    for (size_t i = 0; i < points.size(); ++i) out.push_back({ {}, points[i].value, points[i].go == host::Go::Step });
    for (size_t i : read) out[i].text = text(fromNorm(on, points[i].value));
    if (points.size() > 4)
        for (const auto i : { std::min_element(points.begin(), points.end(), [](const auto& a, const auto& b) { return a.value < b.value; }),
                              std::max_element(points.begin(), points.end(), [](const auto& a, const auto& b) { return a.value < b.value; }) })
            out[(size_t)(i - points.begin())].text = text(fromNorm(on, i->value));
    return out;
}

std::string curveName(const host::CurveTarget& target)
{
    const std::string send = "send " + std::to_string(target.send + 1);
    switch (target.kind) {
    case CurveKind::Volume: return "volume";
    case CurveKind::Pan: return "pan";
    case CurveKind::Mute: return "mute";
    case CurveKind::SendLevel: return send;
    case CurveKind::SendOn: return send + " on";
    case CurveKind::Parameter: break;
    }
    return host::pluginId(target.device) + " parameter " + std::to_string(target.param);
}

std::optional<CurveName> curveNamed(const host::CurveTarget& target, bool midi)
{
    CurveName out;
    out.name = curveName(target);
    out.value.target = target;
    out.value.midi = midi;
    if (target.kind == CurveKind::Parameter) {
        host::ParameterPlace p;
        if (host::findParameter(host::pluginId(target.device), target.param, p) != host::Found::Yes) return std::nullopt;
        out.value.parameter = std::move(p);
    } else if (!midi) {
        const uint64_t channel = target.track ? host::channelOf(target.track) : 0;
        out.value.speaks = channel ? channel : host::someOutput();
    }
    return out;
}

Json controllerValue(host::ControllerKind kind, double exact)
{
    if (kind != host::ControllerKind::PitchBend) return Json(curves::stepOfExact(exact));
    return Json(rounded(curves::bendOfExact(exact), 10));
}

Json placeOf(double at, host::Bars& bars)
{
    Json out = Json::array();
    if (const std::optional<host::Bar> b = bars.around(at)) out.push((int64_t)b->number).push(rounded(std::max(1.0, b->beatAt(at)), 1000));
    return out;
}

namespace {

// The name of the shape; of one that is bent by hand its numbers, which a write takes back.
Json shapeOf(const host::CurvePoint& p)
{
    if (const std::string name = curves::shapeName(p); name != "curve") return Json(name);
    Json bend = Json::array().push(rounded(p.x, 10000)).push(rounded(p.y, 10000));
    if (std::fabs(p.weight - 1) >= 0.0001) bend.push(rounded(p.weight, 10000));
    return bend;
}

// "list": [[bar, beat, value, shape], ..], thinned beyond 200 points, and then "thinned_from".
void listPoints(Json& out, const char* key, const std::vector<host::CurvePoint>& points, host::Bars& bars, const std::function<Json(double)>& value)
{
    Json rows = Json::array();
    for (size_t i : curves::thinned(points, kMostListed)) {
        Json row = placeOf(points[i].at, bars);
        row.push(value(points[i].value)).push(shapeOf(points[i]));
        rows.push(std::move(row));
    }
    out.set(key, std::move(rows));
    if (points.size() > kMostListed) out.set("thinned_from", (int64_t)points.size());
}

} // namespace

void describeCurve(Json& out, const std::vector<host::CurvePoint>& points, host::Bars& bars, const std::function<Json(double)>& value, bool list)
{
    out.set("points", (int64_t)points.size());
    if (points.empty()) return;
    const auto [low, high] = std::minmax_element(points.begin(), points.end(), [](const auto& a, const auto& b) { return a.value < b.value; });
    out.set("start", placeOf(points.front().at, bars)).set("end", placeOf(points.back().at, bars));
    out.set("lowest", value(low->value)).set("highest", value(high->value));
    if (list) listPoints(out, "list", points, bars, value);
}

Json curveRecord(const std::vector<host::CurvePoint>& curve, double from, double to, host::Bars& bars, const std::function<Json(double)>& value)
{
    Json out = Json::object().set("from", placeOf(from, bars));
    const bool range = to - from >= curves::kNear;
    if (range) out.set("to", placeOf(to, bars));
    std::vector<host::CurvePoint> in;
    const auto endAt = [&](double at) {
        const auto next = std::find_if(curve.begin(), curve.end(), [&](const host::CurvePoint& p) { return p.at > at - curves::kNear; });
        if (next == curve.begin() || (next != curve.end() && next->at < at + curves::kNear)) return;
        in.push_back({ at, *curves::valueAt(curve, at), std::prev(next)->go == host::Go::Step ? host::Go::Step : host::Go::Line });
    };
    endAt(from);
    for (const host::CurvePoint& p : curve)
        if (p.at > from - curves::kNear && p.at < to + curves::kNear) in.push_back(p);
    if (range) endAt(to);
    if (!in.empty()) listPoints(out, "points", in, bars, value);
    return out;
}

} // namespace cunductor::requests
