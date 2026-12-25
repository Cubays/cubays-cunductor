// What is known of controller lanes and automation curves without Cubase: shapes, the values he reads, and the points that
// replace a range and leave the rest as it was.
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "cunductor/controllers.h"
#include "cunductor/curve.h"
#include "cunductor/words.h"

namespace cunductor::requests::curves {

constexpr double kTick = 1.0 / 480;         // Cubase's
constexpr double kNear = kTick / 4;         // two places are one

// ---- shapes: "ramp", "step", "slow_start", "fast_start". Few and the same ones: Cubase keeps about 160 KB of memory for
// every curve shape that is new to it.
bool shapeNamed(const std::string& name, host::CurvePoint& point);
const char* shapeName(const host::CurvePoint& point);       // "curve" for one that is none of these

// ---- controller values. Cubase keeps them as one number 0..1 with the middle, 64 of 127, at 0.5.
double exactOfStep(int step);               // 0..127
int stepOfExact(double exact);
inline double exactOfBend(double percent) { return 0.5 + percent / 200; }
inline double bendOfExact(double exact) { return (exact - 0.5) * 200; }
std::string controllerName(host::ControllerKind kind, int number);      // "CC 1 Modulation", "Pitch Bend"
bool isSwitchController(int number);        // only steps mean something: pedals, bank and parameter numbers
std::string controllerText(host::ControllerKind kind, double exact);    // "90", "-12.5 %"

// ---- a controller lane: its events from the left
std::optional<double> valueAt(const std::vector<host::CurvePoint>& lane, double place);
struct LanePlan {
    double from = 0, to = 0;                // take away what starts in [from, to)
    std::vector<host::CurvePoint> write;    // ... and write these
};
// `fresh` are the new points, rising, all in [from, to]; empty = the range is cleared. `end`: of the part, where nothing
// can be written any more. Outside the range the lane sounds as before, as far as it had a value there.
LanePlan planLane(const std::vector<host::CurvePoint>& lane, double end, double from, double to, std::vector<host::CurvePoint> fresh);

// The points of an automation curve: `from` and `to` get the first and the last value where no point is there, and a step on
// a curve that moves between its points is made with a second point just before the next one.
std::vector<host::CurvePoint> curvePoints(std::vector<host::CurvePoint> fresh, double from, double to, bool stepped);

// Automation outside [from, to]: true when there is none, or only the points a write leaves beside its range (one tick away,
// and at the start of the project) to keep the one value the curve had there. Cleared, such a curve is empty again. A switch that
// was back at that value by itself at the end of the range (`stepped`) needs no point beside it.
bool nothingElse(const std::vector<host::CurvePoint>& curve, double from, double to, bool stepped);
// Down to `silence` from something louder.
bool fadesOut(const std::vector<host::CurvePoint>& points, double silence);
// The curve has points of its own behind `to`; the one a write leaves a tick behind its range is none.
bool goesOn(const std::vector<host::CurvePoint>& curve, double to);
// Where that left one is: the first point behind `to`, one tick away.
std::optional<double> leftBehind(const std::vector<host::CurvePoint>& curve, double to);
// How far a value holds from `at`: to the next point; past a point that only keeps an older value for the last tick before the
// one after it. None = the plain next point.
std::optional<double> holdsPast(const std::vector<host::CurvePoint>& curve, double at);

bool samePoints(const std::vector<host::CurvePoint>& a, const std::vector<host::CurvePoint>& b);
// The automation from `from` to `to` as a curve of its own: a point at each end with what the curve gives there, and a bent
// segment that runs past an end cut so that it sounds the same. A jump right at `to` belongs to what follows.
std::vector<host::CurvePoint> stretch(const std::vector<host::CurvePoint>& curve, double from, double to);
// Flat at `limit` where it lies above that, or below: a point where it gets there lets the rest of the segment go as before. Of what
// is cut off below, points at `rest` or under it are let alone, and so are the segments from and to them.
std::vector<host::CurvePoint> cutOff(const std::vector<host::CurvePoint>& curve, double limit, bool above, double rest);

// At most `most` of them, with the first, the last and the extremes of every stretch.
std::vector<size_t> thinned(const std::vector<host::CurvePoint>& points, size_t most);

struct Shown {
    Words text;
    double value;                           // to say "rising" and to find the extremes
    bool step;                              // it holds up to the next one
};
// "0 rising to 90", "0 to 127, 14 points"; "" without points.
Words inShort(const std::vector<Shown>& points);

} // namespace cunductor::requests::curves
