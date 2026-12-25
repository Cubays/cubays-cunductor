// The pure half of controllers.write and automation.write: what is put into a lane and what stays.
#include <algorithm>
#include <cmath>

#include "../src/curve_math.h"
#include "check.h"

using namespace cunductor;
using namespace cunductor::requests;
using host::CurvePoint;
using host::Go;

namespace {

bool near(double a, double b, double by = 1e-4) { return std::fabs(a - b) <= by; }

// The lane once the plan is carried out.
std::vector<CurvePoint> applied(const std::vector<CurvePoint>& lane, const curves::LanePlan& plan)
{
    std::vector<CurvePoint> out;
    for (const CurvePoint& p : lane)
        if (p.at < plan.from - curves::kNear || p.at >= plan.to - curves::kNear) out.push_back(p);
    out.insert(out.end(), plan.write.begin(), plan.write.end());
    std::stable_sort(out.begin(), out.end(), [](const CurvePoint& a, const CurvePoint& b) { return a.at < b.at; });
    return out;
}

// A lane with a ramp or a curve across the range sounds as before outside of it, and has the new points inside.
void outsideStays()
{
    CurvePoint curve{ 0, 0.1, Go::Curve };
    CHECK(curves::shapeNamed("slow_start", curve));
    for (const CurvePoint& first : { CurvePoint{ 0, 0.1, Go::Line }, curve, CurvePoint{ 0, 0.1, Go::Step } }) {
        const std::vector<CurvePoint> lane = { first, { 24, 0.8, Go::Step } };
        const auto after = applied(lane, curves::planLane(lane, 32, 8, 16, { { 8, 0.0, Go::Line }, { 16, 0.7, Go::Line } }));
        for (double at : { 0.0, 2.0, 5.5, 7.9, 16.1, 19.0, 23.0, 24.0, 30.0 }) CHECK(near(*curves::valueAt(after, at), *curves::valueAt(lane, at)));
        CHECK(near(*curves::valueAt(after, 8), 0) && near(*curves::valueAt(after, 12), 0.35) && near(*curves::valueAt(after, 16), 0.7));
    }
}

void borders()
{
    // Nothing was there: nothing is put around the new points, and the last one holds.
    auto plan = curves::planLane({}, 32, 8, 16, { { 8, 0.2, Go::Line }, { 16, 0.7, Go::Line } });
    CHECK(plan.write.size() == 2 && plan.write[1].go == Go::Step && plan.from == 8);
    // The range is wider than the points: the first value from "from", the old lane again only after "to".
    const std::vector<CurvePoint> lane = { { 0, 0.5, Go::Step } };
    plan = curves::planLane(lane, 32, 8, 16, { { 10, 0.9, Go::Line }, { 12, 1.0, Go::Line } });
    CHECK(plan.write.size() == 4 && plan.write[0].at == 8 && plan.write[0].value == 0.9 && plan.write[3].at == 16 && plan.write[3].value == 0.5);
    // The value after is the one the new points end with: nothing more is needed.
    CHECK(curves::planLane(lane, 32, 8, 16, { { 8, 0.9, Go::Line }, { 16, 0.5, Go::Line } }).write.size() == 2);
    // Up to the end of the part there is nothing to restore.
    CHECK(curves::planLane(lane, 16, 8, 16, { { 8, 0.9, Go::Line } }).write.size() == 1);
    // Clearing a range: what held before it holds through it, and the old value comes back after it.
    const std::vector<CurvePoint> two = { { 0, 0.5, Go::Step }, { 10, 0.9, Go::Step } };
    const auto cleared = applied(two, curves::planLane(two, 32, 8, 16, {}));
    CHECK(near(*curves::valueAt(cleared, 12), 0.5) && near(*curves::valueAt(cleared, 17), 0.9));
}

void shapes()
{
    CurvePoint p;
    for (const char* name : { "ramp", "step", "slow_start", "fast_start" }) CHECK(curves::shapeNamed(name, p) && std::string(curves::shapeName(p)) == name);
    CHECK(!curves::shapeNamed("sine", p));
    for (int i = 0; i < 128; ++i) CHECK(curves::stepOfExact(curves::exactOfStep(i)) == i);
    CHECK(curves::exactOfStep(64) == 0.5 && curves::exactOfStep(127) == 1 && curves::exactOfBend(-100) == 0 && curves::bendOfExact(1) == 100);
    CHECK(curves::isSwitchController(64) && !curves::isSwitchController(1) && curves::controllerName(host::ControllerKind::Cc, 1) == "CC 1 Modulation");
}

void automationPoints()
{
    // A step on a curve that moves between its points: a second point just before the next one.
    const auto points = curves::curvePoints({ { 8, 0.2, Go::Step }, { 16, 0.6, Go::Line } }, 8, 16, false);
    CHECK(points.size() == 3 && near(points[1].at, 16 - curves::kTick, 1e-9) && points[1].value == 0.2 && points[0].go == Go::Line);
    CHECK(curves::curvePoints({ { 8, 0, Go::Step }, { 16, 1, Go::Step } }, 8, 16, true).size() == 2);
    // "from" and "to" beyond the points hold the first and the last value.
    const auto wide = curves::curvePoints({ { 10, 0.2, Go::Line }, { 12, 0.6, Go::Line } }, 8, 16, false);
    CHECK(wide.size() == 4 && wide[0].at == 8 && wide[0].value == 0.2 && wide[3].at == 16 && wide[3].value == 0.6);
}

// A stretch of automation sounds as the curve did there, cut bent segments included; a jump at its end stays behind.
void stretches()
{
    const std::vector<CurvePoint> curve = { { 0, 0.1, Go::Curve, 0.8f, 0.2f }, { 16, 0.9, Go::Line }, { 24, 0.3, Go::Step }, { 32, 0.5, Go::Line } };
    for (const auto& [from, to] : { std::pair{ 4.0, 12.0 }, std::pair{ 4.0, 20.0 }, std::pair{ 18.0, 28.0 }, std::pair{ 0.0, 16.0 }, std::pair{ 26.0, 40.0 } }) {
        const auto cut = curves::stretch(curve, from, to);
        CHECK(cut.front().at == from && cut.back().at == to);
        for (double at = from; at < to - 0.1; at += 0.7) CHECK(near(*curves::valueAt(cut, at), *curves::valueAt(curve, at), 1e-3));
        CHECK(near(*curves::valueAt(cut, to), *curves::valueAt(curve, to), 1e-3));
    }
    const std::vector<CurvePoint> jump = { { 0, 0.2, Go::Line }, { 8 - curves::kTick, 0.2, Go::Line }, { 8, 0.9, Go::Line }, { 12, 0.9, Go::Line } };
    CHECK(near(curves::stretch(jump, 0, 8).back().value, 0.2) && near(curves::stretch(jump, 8, 12).front().value, 0.9));
    const auto before = curves::stretch({ { 8, 0.4, Go::Line }, { 16, 0.6, Go::Line } }, 0, 4);
    CHECK(before.size() == 2 && before.front().value == 0.4 && before.back().value == 0.4);
    CHECK(curves::stretch({}, 0, 4).empty());
}

// What is cut off lies on the limit, the rest of a bent segment is what it was.
void cutOffFlat()
{
    CurvePoint up{ 0, 0.2, Go::Curve };
    CHECK(curves::shapeNamed("slow_start", up));
    const std::vector<CurvePoint> curve = { up, { 16, 0.9, up.go, up.x, up.y }, { 32, 0.1, Go::Line } };
    for (const bool above : { true, false }) {
        const std::vector<CurvePoint> cut = curves::cutOff(curve, 0.5, above, -1);
        CHECK(cut.size() == 5);
        for (double at = 0; at < 34; at += 0.7) {
            const double was = *curves::valueAt(curve, at);
            CHECK(near(*curves::valueAt(cut, at), above ? std::min(was, 0.5) : std::max(was, 0.5)));
        }
    }
    CHECK(curves::cutOff({ { 0, 0.5, Go::Line }, { 16, 0, Go::Line } }, 0.1, false, 0).size() == 2);         // it falls to silence as it did
    const std::vector<CurvePoint> jump = curves::cutOff({ { 0, 0.2, Go::Line }, { 8, 0.2, Go::Line }, { 8, 0.9, Go::Line } }, 0.5, true, 0);
    CHECK(jump.size() == 3 && jump[2].value == 0.5);
}

void inShortAndThinned()
{
    CHECK(curves::inShort({ { "0", 0, false }, { "90", 0.7, false } }) == "0 rising to 90");
    CHECK(curves::inShort({ { "90", 0.7, true }, { "0", 0, false } }) == "90 then 0");
    CHECK(curves::inShort({ { "5", 0.1, false }, { "5", 0.1, false } }) == "5");
    std::vector<curves::Shown> many(9, { "1", 0.1, false });
    many[3] = { "7", 0.7, false };
    CHECK(curves::inShort(many) == "1 to 7, 9 points");

    std::vector<CurvePoint> points;
    for (int i = 0; i < 5000; ++i) points.push_back({ (double)i, i == 1234 ? 1.0 : 0.5, Go::Step });
    const auto kept = curves::thinned(points, 200);
    CHECK(kept.size() <= 200 && kept.front() == 0 && kept.back() == 4999 && std::find(kept.begin(), kept.end(), 1234u) != kept.end() && std::is_sorted(kept.begin(), kept.end()));
}

} // namespace

void curveMathTests()
{
    outsideStays();
    borders();
    shapes();
    automationPoints();
    stretches();
    cutOffFlat();
    inShortAndThinned();
}
