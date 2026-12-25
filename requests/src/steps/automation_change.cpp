// {"kind":"automation.change","track":"$bass","value":"volume","by":2}      "from" and "to": only there; the value as in automation.write
// The curve that is there goes up or down with its points and shapes. "by" is in the units of the value: dB, pan of 100, the
// numbers of a MIDI track, 0..1 of a parameter. Silence stays silence, and so does "off" of a MIDI track.
#include <algorithm>
#include <cmath>

#include "../curve_math.h"
#include "names.h"
#include "new_curve.h"

namespace cunductor::requests {
namespace {

using host::CurveKind;
using host::CurvePoint;

bool isLevel(const CurveValue& v) { return !v.midi && (v.target.kind == CurveKind::Volume || v.target.kind == CurveKind::SendLevel); }
bool isSwitch(const CurveValue& v) { return v.target.kind == CurveKind::Mute || v.target.kind == CurveKind::SendOn || (v.parameter && v.parameter->steps == 1); }

// The last value on the way up or down that is no "off".
double endOf(const CurveValue& v, bool up)
{
    switch (v.target.kind) {
    case CurveKind::Volume:
    case CurveKind::SendLevel: return v.midi ? (up ? 127 : 0) : up ? v.max : -120;
    case CurveKind::Pan: return (up ? 1 : -1) * (v.midi ? 63 : 100);
    default: return up ? 1 : 0;
    }
}

struct Moved {
    std::vector<CurvePoint> points;             // empty = Cubase does not say where on the fader a level is
    std::vector<const CurvePoint*> past;        // those of the old curve that would go past the end
};
// A line stays one on the fader's way, which is even in dB down to about -20 dB. On a line from there into silence what lies
// between its points moves by less than `by`.
Moved moved(const CurveValue& v, const std::vector<CurvePoint>& curve, double by)
{
    const bool up = by > 0;
    const double end = endOf(v, up), rest = isLevel(v) || v.midi ? 0 : -1;         // what lies there stays
    const auto norm = [&](double value) { return v.toNorm(v.target, value); };
    const std::optional<double> limit = norm(end - by), last = norm(end), none = norm(0), step = norm(by);
    if (!limit || !last || !none || !step) return {};
    Moved out;
    for (const CurvePoint& p : curve)
        if (p.value > rest && (up ? p.value > *limit + 1e-6 : p.value < *limit - 1e-6)) out.past.push_back(&p);
    out.points = curves::cutOff(curve, *limit, up, rest);
    for (CurvePoint& p : out.points) {
        if (p.value <= rest) continue;
        const std::optional<double> to = isLevel(v) ? norm(v.fromNorm(v.target, p.value) + by) : p.value + (*step - *none);
        if (!to) return {};
        p.value = up ? std::min(*to, *last) : std::max(*to, *last);
        if (v.parameter && v.parameter->steps > 0) p.value = std::round(p.value * v.parameter->steps) / v.parameter->steps;
    }
    return out;
}

} // namespace

MadeStep automationChange(const Json& args, TaskDraft& draft)
{
    const CurveMeant meant = curveMeant(args, draft);
    if (!meant.reason.empty()) return noStep(meant.reason.c_str(), meant.why);
    const CurveValue& v = meant.value;
    if (isSwitch(v)) return noStep("bad_step", "This value is a switch, nothing of it is higher or lower: automation.write writes its curve.");
    double by = args["by"].isNumber() ? args["by"].numberOr(0) : 0;
    if (!std::isfinite(by) || !by) return noStep("bad_step", "\"by\" is a number: how much higher the curve goes, negative = lower.");
    if (const int steps = v.parameter ? v.parameter->steps : 0; steps > 0 && !(by = std::round(by * steps) / steps))
        return noStep("bad_step", "This parameter has " + std::to_string(steps + 1) + " values from 0 to 1: \"by\" is at least 1 divided by " + std::to_string(steps) + '.');
    std::optional<host::Lane> lane;
    if (std::optional<MadeStep> no = unwritable(meant, lane)) return std::move(*no);

    const double length = draft.song()->length;
    double from = 0, to = length;
    for (const auto& [key, out] : { std::pair{ "from", &from }, std::pair{ "to", &to } }) {
        if (args[key].isNull()) continue;
        const std::vector<Json>& place = args[key].items();
        if (place.size() != 2) return noStep("bad_step", "\"from\" and \"to\" are [bar, beat].");
        if (const std::string why = readPlace(place[0], place[1], draft.bars, *out); !why.empty()) return noStep("bad_point", why + '.');
    }
    if (from < 0 || from > length || to > length + host::kSamePlace)
        return noStep("bad_point", "A place lies outside the project, which goes from bar " + std::to_string(draft.song()->firstBar) + " to bar " + std::to_string(draft.song()->lastBar) + '.');
    if (to - from < curves::kNear) return noStep("bad_step", "\"to\" lies behind \"from\".");
    to = std::min(to, length);

    if (!draft.claim("automation " + meant.key)) return noStep("twice", "An earlier step of this task writes the automation of this value already: move the curve in a second task.");
    const std::vector<CurvePoint> whole = meant.track && meant.track->made ? std::vector<CurvePoint>() : wholeCurve(v.target);
    if (whole.empty()) return noStep("no_curve", "This value has no automation curve: mix.set, send.set or parameter.set sets it for the whole song.");
    std::vector<CurvePoint> old = whole;
    if (const bool start = from < curves::kNear, end = to > length - curves::kNear; !start || !end) {
        old = curves::stretch(whole, from, to);
        // Up to the end of the project nothing is kept beside the range: the curve needs no further point there.
        if (start && whole.front().at < to - curves::kNear && whole.front().at > curves::kNear) old.erase(old.begin());
        if (end && whole.back().at > from + curves::kNear && whole.back().at < length - curves::kNear) old.pop_back();
    }
    Moved now = moved(v, old, by);
    if (now.points.empty()) return noStep("unreadable", "Cubase does not say where on the fader these levels are.");
    if (curves::samePoints(now.points, old)) return noStep("no_change", "The curve is at the end of its scale there already, or silent.");

    CurveWrite what;
    what.track = meant.track;
    what.value = v;
    what.from = from;
    what.to = to;
    what.stay = false;
    what.asKept = what.moved = true;
    edit::Description d;
    d.wanted.text = curves::inShort(v.shown(now.points, v.target));
    d.newCurve = curveRecord(now.points, from, to, draft.bars, [&](double norm) { return v.json(v.fromNorm(v.target, norm)); }).dump();
    what.points = std::move(now.points);
    MadeStep made = curveStep(std::move(what), meant, std::move(d), lane, false, draft);
    if (!now.past.empty())
        made.notes = Json::object().set("limited", Json::object().set("at", v.json(endOf(v, by > 0))).set("points", (int64_t)now.past.size())
                                                       .set("first", placeOf(now.past.front()->at, draft.bars)).set("last", placeOf(now.past.back()->at, draft.bars)));
    return made;
}

} // namespace cunductor::requests
