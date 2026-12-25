// {"kind":"automation.copy","track":"$bass","value":"volume","from":[9,1],"to":[13,1],"at":[17,1],"onto":{"track":"$pad"}}
// The curve between "from" and "to" replaces what is at "at", as long as it is. "onto": which value gets it, in the keys of
// the step; what is left out is the source's.
#include <algorithm>

#include "../curve_math.h"
#include "cunductor/texts.h"
#include "curve_args.h"
#include "names.h"
#include "new_curve.h"

namespace cunductor::requests {
namespace {

using host::CurveKind;
using host::CurvePoint;

// A curve can be copied to a value of the same of these.
int sortOf(const CurveValue& v)
{
    switch (v.target.kind) {
    case CurveKind::Volume:
    case CurveKind::SendLevel: return v.midi ? 1 : 0;       // the volume of a MIDI track is on another scale
    case CurveKind::Pan: return 2;
    case CurveKind::Mute:
    case CurveKind::SendOn: return 3;
    default: return 4;
    }
}

Json ontoArgs(const Json& args)
{
    const Json& onto = args["onto"];
    const auto any = [](const Json& j, std::initializer_list<const char*> keys) {
        return std::any_of(keys.begin(), keys.end(), [&](const char* k) { return !j[k].isNull(); });
    };
    const bool ofPlugin = any(onto, { "plugin", "parameter" }) || (!any(onto, { "track", "value", "send" }) && any(args, { "plugin" }));
    Json out = Json::object();
    for (const char* key : ofPlugin ? std::initializer_list<const char*>{ "plugin", "parameter" } : std::initializer_list<const char*>{ "track", "value", "send" })
        if (const Json& v = onto[key].isNull() ? args[key] : onto[key]; !v.isNull()) out.set(key, v);
    return out;
}

} // namespace

MadeStep automationCopy(const Json& args, TaskDraft& draft)
{
    if (!args["onto"].isNull() && !args["onto"].isObject()) return noStep("bad_step", "\"onto\" is an object, for example {\"track\":\"$pad\"}.");
    const CurveMeant source = curveMeant(args, draft);
    if (!source.reason.empty()) return noStep(source.reason.c_str(), source.why);
    double from = 0, to = 0, at = 0;
    for (const auto& [key, out] : { std::pair{ "from", &from }, std::pair{ "to", &to }, std::pair{ "at", &at } }) {
        const std::vector<Json>& place = args[key].items();
        if (place.size() != 2) return noStep("bad_step", "\"from\", \"to\" and \"at\" are [bar, beat].");
        if (const std::string why = readPlace(place[0], place[1], draft.bars, *out); !why.empty()) return noStep("bad_point", why + '.');
    }
    if (to - from < curves::kNear) return noStep("bad_step", "\"to\" lies behind \"from\".");

    const CurveMeant meant = curveMeant(ontoArgs(args), draft);
    if (!meant.reason.empty()) return noStep(meant.reason.c_str(), meant.why);
    if (sortOf(source.value) != sortOf(meant.value))
        return noStep("other_kind", "A curve is copied to a value of the same kind: a volume or send level, a pan, a mute or send on/off, or a plug-in parameter.");
    std::optional<host::Lane> lane;
    if (std::optional<MadeStep> no = unwritable(meant, lane)) return std::move(*no);

    const double end = at + (to - from), length = draft.song()->length;
    if (from < 0 || at < 0 || to > length + host::kSamePlace || end > length + host::kSamePlace)
        return noStep("bad_point", "A place lies outside the project, which goes from bar " + std::to_string(draft.song()->firstBar) + " to bar " + std::to_string(draft.song()->lastBar) + '.');
    // An earlier step may write the source: then the points are those it leaves.
    const bool later = draft.claimed("automation " + source.key);
    const std::vector<CurvePoint> seen = source.track && source.track->made ? std::vector<CurvePoint>() : wholeCurve(source.value.target);
    if (!later && seen.empty()) return noStep("no_change", "There is no automation curve to copy.");
    if (!draft.claim("automation " + meant.key))
        return noStep("twice", "An earlier step of this task writes this curve already: copy to this place in a second task.");

    CurveWrite what;
    what.track = meant.track;
    what.value = meant.value;
    what.from = at;
    what.to = std::min(end, length);
    what.stay = false;
    // A send level and a volume lie differently in 0..1: over dB then.
    what.asKept = source.value.target.kind == meant.value.target.kind;
    what.copied = [source, from, to, at, convert = !what.asKept] {
        std::vector<CurvePoint> points = curves::stretch(wholeCurve(source.target()), from, to);
        for (CurvePoint& p : points) {
            p.at += at - from;
            if (convert) p.value = source.value.fromNorm(source.target(), p.value);
        }
        return points;
    };
    if (!later) what.sourceChanged = [source, seen] { return !curves::samePoints(wholeCurve(source.target()), seen); };

    edit::Description d;
    d.wanted.text = say("copied from {0}", rangeText(from, to, draft.bars));
    if (!later) {
        std::vector<CurvePoint> points = curves::stretch(seen, from, to);
        for (CurvePoint& p : points) p.at += at - from;
        const CurveMeant& reads = meant.track && meant.track->made ? source : meant;
        d.newCurve = curveRecord(points, at, what.to, draft.bars, [&](double norm) {
            const double v = source.value.fromNorm(source.target(), norm);
            return reads.value.target.kind == CurveKind::Parameter ? reads.value.json(norm) : reads.value.json(v);
        }).dump();
    }
    if (source.track && source.track->made) d.needs.push_back(source.track->step);
    return curveStep(std::move(what), meant, std::move(d), lane, false, draft);
}

} // namespace cunductor::requests
