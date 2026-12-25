// One value that can be automated: its numbers as he and the client write them, and as Cubase keeps them, 0..1. The units:
// dB (-255 = silence), pan -100..100, MIDI numbers, 0 and 1 of a switch, 0..1 of a parameter.
#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "curve_math.h"
#include "cunductor/automation.h"
#include "cunductor/controllers.h"
#include "cunductor/json.h"
#include "cunductor/parameter.h"
#include "cunductor/song.h"

namespace cunductor::requests {

constexpr double kSilence = -255;               // "-oo"

struct CurveValue {
    host::CurveTarget target;                   // track = 0 while the task has still to make it
    bool midi = false;                          // of a MIDI track
    uint64_t speaks = 0;                        // a channel that turns dB and pan into text
    std::optional<host::ParameterPlace> parameter;
    double max = 6.02;                          // of dB

    // A value of the client. "" = `out` is it, else why it is none, without a full stop.
    std::string read(const Json& j, double& out) const;
    Words text(double v) const;                 // as he reads it
    Json json(double v) const;                  // as the client writes it
    std::optional<double> toNorm(const host::CurveTarget& on, double v) const;
    double fromNorm(const host::CurveTarget& on, double norm) const;
    // Points as Cubase keeps them, as he reads them.
    std::vector<curves::Shown> shown(const std::vector<host::CurvePoint>& points, const host::CurveTarget& on) const;
};

// What a curve of the project is, for the reading tools. name: "volume", "send 1", "p-7 parameter 44". None = it cannot be told.
struct CurveName {
    std::string name;
    CurveValue value;
};
std::string curveName(const host::CurveTarget& target);         // without a look at the parameter
std::optional<CurveName> curveNamed(const host::CurveTarget& target, bool midi);

// The value of a controller as the client writes it: 0..127, pitch bend in percent.
Json controllerValue(host::ControllerKind kind, double exact);

// [bar, beat]
Json placeOf(double at, host::Bars& bars);
// {"points","start":[bar,beat],"end","lowest","highest"} into `out`; with `list` also "list": [[bar, beat, value, shape], ..],
// thinned beyond 200 points, and then "thinned_from".
void describeCurve(Json& out, const std::vector<host::CurvePoint>& points, host::Bars& bars, const std::function<Json(double)>& value, bool list);
// What a curve has from `from` to `to`, in the keys of the step that writes it, for the history: {"from","to","points"}, points and
// "thinned_from" as above. Where the curve has no point at an end of the range, what it is there counts as one.
Json curveRecord(const std::vector<host::CurvePoint>& curve, double from, double to, host::Bars& bars, const std::function<Json(double)>& value);

} // namespace cunductor::requests
