// {"kind":"automation.write","track":"$bass","value":"volume","points":[[9,1,-6],[13,1,-3]]}
// "value": "volume", "pan", "mute", "send" or "send_on" (with "send", from 1); or "plugin" and "parameter" instead of
// "track" and "value". [bar, beat, value] with an optional shape. The points replace the curve from the first to the last
// of them, or from "from" to "to"; without points that range is cleared. One point without "to" holds up to the next one.
// "after": "back" = behind the range the value from before, "stay" = the last value up to the next point; see `stay`.
#include <algorithm>

#include "cunductor/host.h"

#include "curve_args.h"
#include "names.h"
#include "new_curve.h"

namespace cunductor::requests {

using host::CurveKind;
using host::CurvePoint;

MadeStep automationWrite(const Json& args, TaskDraft& draft)
{
    const CurveMeant meant = curveMeant(args, draft);
    if (!meant.reason.empty()) return noStep(meant.reason.c_str(), meant.why);
    const CurveValue& v = meant.value;
    const bool made = meant.track && meant.track->made;
    std::optional<host::Lane> lane;
    if (std::optional<MadeStep> no = unwritable(meant, lane)) return std::move(*no);
    CurveWrite what;
    what.track = meant.track;
    what.value = v;
    const bool stepped = lane ? lane->stepped : v.target.kind == CurveKind::Mute || v.target.kind == CurveKind::SendOn;

    CurveArgs asked;
    const auto value = [&v](const Json& j, double& out) { return v.read(j, out); };
    if (const std::string why = curveArgs(args, draft.bars, value, stepped ? "step" : "ramp", asked); !why.empty()) return noStep("bad_point", why);
    const double length = draft.song()->length;
    if (asked.from < 0 || asked.to > length + host::kSamePlace) return noStep("bad_point", "A place lies outside the project, which goes from bar " + std::to_string(draft.song()->firstBar) + " to bar " + std::to_string(draft.song()->lastBar) + '.');
    asked.to = std::min(asked.to, length);
    if (!stepped && !host::automationCanCurve() && std::any_of(asked.points.begin(), asked.points.end(), [](const CurvePoint& p) { return p.go == host::Go::Curve; }))
        return noStep("no_curves", "Curved segments cannot be written in this Cubase version: use \"ramp\".");
    const bool holds = asked.points.size() == 1 && !asked.toGiven && asked.to - asked.from < curves::kNear;
    what.from = asked.from;
    what.to = asked.to;
    const Json& behind = args["after"];
    if (!behind.isNull() && behind.str() != "back" && behind.str() != "stay") return noStep("bad_step", "\"after\" is \"back\" or \"stay\".");
    if (holds && behind.str() == "back") return noStep("bad_step", "One point without \"to\" stays. For \"back\" give a \"to\", where the old value returns.");
    if (holds) what.stay = true;
    else if (!behind.isNull()) what.stay = behind.str() == "stay";
    const bool level = !v.midi && (v.target.kind == CurveKind::Volume || v.target.kind == CurveKind::SendLevel);
    what.fade = level && curves::fadesOut(asked.points, kSilence);

    if (!draft.claim("automation " + meant.key)) return noStep("twice", "An earlier step of this task writes the automation of this value already: put all its points into one step.");
    if (asked.points.empty() && (made || within(wholeCurve(v.target), asked.from, asked.to).empty())) return noStep("no_change", "There are no automation points there.");

    edit::Description d;
    std::vector<curves::Shown> wanted;
    for (const CurvePoint& p : asked.points) wanted.push_back({ v.text(p.value), p.value, p.go == host::Go::Step });
    d.wanted.text = curves::inShort(wanted);
    d.newCurve = curveRecord(asked.points, asked.from, asked.to, draft.bars, [&](double x) { return v.json(x); }).dump();
    what.points = curves::curvePoints(std::move(asked.points), what.from, what.to, stepped);
    return curveStep(std::move(what), meant, std::move(d), lane, holds, draft);
}

} // namespace cunductor::requests
