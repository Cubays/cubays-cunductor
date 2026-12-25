#include "curve_seams.h"

#include <cmath>
#include <string>

#include "cunductor/song_track.h"
#include "curve_math.h"
#include "curve_read.h"
#include "curve_values.h"

namespace cunductor::requests {
namespace {

constexpr double kHeard = 0.01;             // of the range of the value: from here on it is a jump
constexpr size_t kMost = 40;

} // namespace

void curvesThatJump(Json& out, const std::vector<uint64_t>& tracks, const std::vector<double>& places)
{
    host::Bars bars;
    Json list = Json::array();
    int64_t more = 0;
    for (const double at : places) {
        for (const uint64_t track : tracks) {
            for (const host::CurveTarget& t : host::curvesOf(track)) {
                // Cubase leaves both values at the place itself: it is looked at one tick away on either side.
                const std::optional<double> before = host::curveValue(t, at - curves::kTick), after = host::curveValue(t, at + curves::kTick);
                if (!before || !after || std::fabs(*after - *before) < kHeard || !curveMoves(t)) continue;
                const std::optional<host::Track> on = host::readTrack(track);
                const std::optional<CurveName> c = curveNamed(t, on && std::string(on->type) == "midi");
                if (!c) continue;
                if (list.items().size() == kMost) {
                    ++more;
                    continue;
                }
                Json j = Json::object().set("track", host::trackId(track)).set("curve", c->name);
                if (c->value.parameter) j.set("name", c->value.parameter->paramName + " of " + c->value.parameter->pluginName);
                const auto shown = [&](double norm) { return c->value.json(c->value.fromNorm(t, norm)); };
                list.push(std::move(j.set("at", placeOf(at, bars)).set("before", shown(*before)).set("after", shown(*after))));
            }
        }
    }
    if (!list.items().empty()) out.set("curves_jump", std::move(list));
    if (more) out.set("more_curves_jump", more);
}

} // namespace cunductor::requests
