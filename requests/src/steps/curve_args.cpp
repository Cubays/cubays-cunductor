#include "curve_args.h"

#include <algorithm>
#include <cstdio>

#include "cunductor/texts.h"
#include "../curve_math.h"
#include "names.h"

namespace cunductor::requests {
namespace {

// [x, y] or [x, y, weight] of a segment that is bent by hand, as the reading tools give it.
bool bentAs(const Json& shape, host::CurvePoint& p)
{
    const std::vector<Json>& v = shape.items();
    if (v.size() < 2 || v.size() > 3 || !std::all_of(v.begin(), v.end(), [](const Json& j) { return j.isNumber(); })) return false;
    const double x = v[0].numberOr(-1), y = v[1].numberOr(-1), weight = v.size() < 3 ? 1 : v[2].numberOr(-1);
    if (!(x >= 0 && x <= 1 && y >= 0 && y <= 1 && weight > 0 && weight <= 1000)) return false;
    p.go = host::Go::Curve;
    p.x = (float)x, p.y = (float)y, p.weight = (float)weight;
    return true;
}

} // namespace

std::string curveArgs(const Json& args, host::Bars& bars, const std::function<std::string(const Json&, double&)>& value, const char* usual, CurveArgs& out)
{
    const Json& list = args["points"];
    const Json& from = args["from"];
    const Json& to = args["to"];
    if (!list.isNull() && (!list.isArray() || list.items().empty())) return "\"points\" is a list of [bar, beat, value] or [bar, beat, value, shape].";
    if (list.isNull() && (from.isNull() || to.isNull())) return "It needs \"points\", or \"from\" and \"to\" to clear that range.";
    for (size_t i = 0; !list.isNull() && i < list.items().size(); ++i) {
        const std::vector<Json>& v = list.items()[i].items();
        const std::string point = "Point " + std::to_string(i + 1);
        if (v.size() < 3 || v.size() > 4) return point + " is not [bar, beat, value] or [bar, beat, value, shape].";
        host::CurvePoint p;
        if (const std::string why = readPlace(v[0], v[1], bars, p.at); !why.empty()) return point + ": " + why + '.';
        if (const std::string why = value(v[2], p.value); !why.empty()) return point + " has a value that is none here: " + why + '.';
        if (v.size() > 3 && v[3].isArray() ? !bentAs(v[3], p) : !curves::shapeNamed(v.size() < 4 ? usual : v[3].str(), p))
            return point + " has the shape " + v[3].dump() + "; a shape is \"ramp\", \"step\", \"slow_start\", \"fast_start\" or [x, y] from 0 to 1.";
        if (!out.points.empty() && p.at < out.points.back().at + curves::kNear) return point + " is not after the one before it.";
        out.points.push_back(p);
    }
    const auto border = [&](const Json& j, const char* name, double& at) -> std::string {
        if (j.items().size() != 2) return '"' + std::string(name) + "\" is [bar, beat].";
        const std::string why = readPlace(j.items()[0], j.items()[1], bars, at);
        return why.empty() ? why : '"' + std::string(name) + "\": " + why + '.';
    };
    if (!out.points.empty()) out.from = out.points.front().at, out.to = out.points.back().at;
    if (!from.isNull())
        if (const std::string why = border(from, "from", out.from); !why.empty()) return why;
    out.toGiven = !to.isNull();
    if (out.toGiven)
        if (const std::string why = border(to, "to", out.to); !why.empty()) return why;
    if (out.to < out.from - curves::kNear || (out.points.empty() && out.to < out.from + curves::kNear)) return "\"to\" has to be after \"from\".";
    if (!out.points.empty() && (out.points.front().at < out.from - curves::kNear || out.points.back().at > out.to + curves::kNear))
        return "A point lies outside \"from\" and \"to\".";
    return {};
}

Words rangeText(double from, double to, host::Bars& bars, bool open)
{
    if (!open && to - from > 2 * curves::kTick) return barsOf(from, to, bars);
    const std::optional<host::Bar> b = bars.around(from);
    if (!b) return say("outside the project");
    Words place = say("bar {0}", b->number);
    if (from - b->start >= host::kSamePlace) {
        char beat[32];
        snprintf(beat, sizeof beat, "%.4g", b->beatAt(from));
        place = say("bar {0} beat {1}", b->number, beat);
    }
    return open ? say("from {0}", place) : say("at {0}", place);
}

} // namespace cunductor::requests
