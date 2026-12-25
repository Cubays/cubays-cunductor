#include "curve_math.h"

#include "cunductor/texts.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cunductor::requests::curves {
namespace {

using host::CurvePoint;
using host::Go;

struct Named { const char* name; float x, y; };
constexpr Named kCurves[] = { { "slow_start", 0.75f, 0.25f }, { "fast_start", 0.25f, 0.75f } };

// One coordinate of the curve (0,0) .. (c) .. (1,1) whose control point has the weight w, at t. The same as the core's.
double coordinate(double c, double w, double t)
{
    const double a = 1 - t, mid = 2 * t * a * w;
    return (mid * c + t * t) / (a * a + mid + t * t);
}
double tOfX(const CurvePoint& p, double x)
{
    double lo = 0, hi = 1;
    for (int i = 0; i < 50; ++i) {
        const double mid = (lo + hi) / 2;
        (coordinate(p.x, p.weight, mid) < x ? lo : hi) = mid;
    }
    return (lo + hi) / 2;
}

struct Halves {
    CurvePoint left, right;         // only go, x, y and weight
};
// The two curves a curved segment falls into where `share` of its length lies behind.
Halves splitCurve(const CurvePoint& p, double share)
{
    const double s = tOfX(p, share);
    struct H { double x, y, w; };
    const auto lerp = [s](const H& a, const H& b) { return H{ a.x + (b.x - a.x) * s, a.y + (b.y - a.y) * s, a.w + (b.w - a.w) * s }; };
    const H control{ (double)p.x * p.weight, (double)p.y * p.weight, p.weight };
    const H l = lerp({ 0, 0, 1 }, control), r = lerp(control, { 1, 1, 1 }), m = lerp(l, r);
    const double atX = m.x / m.w, atY = m.y / m.w, end = std::sqrt(m.w);
    const auto within = [](double v, double from, double to) { return (float)(to - from > 0 ? std::clamp((v - from) / (to - from), 0.0, 1.0) : 0.5); };
    Halves h;
    h.left.go = h.right.go = Go::Curve;
    h.left.x = within(l.x / l.w, 0, atX), h.left.y = within(l.y / l.w, 0, atY), h.left.weight = (float)(l.w / end);
    h.right.x = within(r.x / r.w, atX, 1), h.right.y = within(r.y / r.w, atY, 1), h.right.weight = (float)(r.w / end);
    return h;
}
void shapeAs(CurvePoint& p, const CurvePoint& from)
{
    p.go = from.go;
    p.x = from.x;
    p.y = from.y;
    p.weight = from.weight;
}

// The last one at or before `place`.
const CurvePoint* under(const std::vector<CurvePoint>& lane, double place)
{
    const auto next = std::upper_bound(lane.begin(), lane.end(), place + kNear, [](double at, const CurvePoint& p) { return at < p.at; });
    return next == lane.begin() ? nullptr : &*(next - 1);
}
const CurvePoint* after(const std::vector<CurvePoint>& lane, const CurvePoint* p)
{
    return p && p != &lane.back() ? p + 1 : nullptr;
}

} // namespace

bool shapeNamed(const std::string& name, CurvePoint& point)
{
    point.x = point.y = 0.5f;
    point.weight = 1;
    if (name == "ramp") return point.go = Go::Line, true;
    if (name == "step") return point.go = Go::Step, true;
    for (const Named& c : kCurves)
        if (name == c.name) {
            point.go = Go::Curve;
            point.x = c.x;
            point.y = c.y;
            return true;
        }
    return false;
}

const char* shapeName(const CurvePoint& p)
{
    if (p.go == Go::Step) return "step";
    if (p.go == Go::Line) return "ramp";
    for (const Named& c : kCurves)
        if (std::fabs(p.x - c.x) < 0.01f && std::fabs(p.y - c.y) < 0.01f && std::fabs(p.weight - 1) < 0.01f) return c.name;
    return "curve";
}

double exactOfStep(int step) { return step <= 64 ? step * (0.5 / 64) : (step - 64) * (0.5 / 63) + 0.5; }
int stepOfExact(double exact) { return exact <= 0.5 ? (int)(exact * 128 + 0.5) : (int)((exact - 0.5) * 126 + 0.5) + 64; }

std::string controllerName(host::ControllerKind kind, int number)
{
    using K = host::ControllerKind;
    if (kind == K::PitchBend) return "Pitch Bend";
    if (kind == K::Aftertouch) return "Aftertouch";
    if (kind == K::PolyPressure) return "Poly Pressure " + std::to_string(number);
    if (kind == K::Program) return "Program Change";
    static constexpr std::pair<int, const char*> kNames[] = {
        { 0, "Bank Select" }, { 1, "Modulation" }, { 2, "Breath" }, { 4, "Foot" }, { 5, "Portamento Time" }, { 7, "Volume" }, { 8, "Balance" },
        { 10, "Pan" }, { 11, "Expression" }, { 64, "Sustain" }, { 65, "Portamento" }, { 66, "Sostenuto" }, { 67, "Soft Pedal" },
        { 71, "Resonance" }, { 72, "Release" }, { 73, "Attack" }, { 74, "Cutoff" }, { 91, "Reverb" }, { 93, "Chorus" },
    };
    std::string s = "CC " + std::to_string(number);
    for (const auto& [n, name] : kNames)
        if (n == number) s += std::string(" ") + name;
    return s;
}

bool isSwitchController(int number) { return number == 0 || number == 32 || (number >= 64 && number <= 69) || (number >= 98 && number <= 101); }

std::string controllerText(host::ControllerKind kind, double exact)
{
    if (kind != host::ControllerKind::PitchBend) return std::to_string(stepOfExact(exact));
    char text[32];
    const double percent = std::round(bendOfExact(exact) * 10) / 10;
    snprintf(text, sizeof text, "%g %%", percent == 0 ? 0.0 : percent);
    return text;
}

std::optional<double> valueAt(const std::vector<CurvePoint>& lane, double place)
{
    const CurvePoint* a = under(lane, place);
    if (!a) return std::nullopt;
    const CurvePoint* b = after(lane, a);
    if (a->go == Go::Step || !b || b->at - a->at < kNear) return a->value;
    double share = std::clamp((place - a->at) / (b->at - a->at), 0.0, 1.0);
    if (a->go == Go::Curve) share = coordinate(a->y, a->weight, tOfX(*a, share));
    return a->value + (b->value - a->value) * share;
}

LanePlan planLane(const std::vector<CurvePoint>& lane, double end, double from, double to, std::vector<CurvePoint> fresh)
{
    LanePlan plan{ from, to + kTick / 2, {} };
    if (!fresh.empty()) {
        if (fresh.front().at > from + kNear) fresh.insert(fresh.begin(), CurvePoint{ from, fresh.front().value, Go::Step });
        fresh.back().go = Go::Step;         // else it would ramp to whatever comes after
    }
    // A ramp that crosses the left border would lead to the new values from where it starts: it is stopped one tick before.
    std::optional<double> held;
    const CurvePoint* a = under(lane, from - kNear * 2);
    const CurvePoint* b = a ? after(lane, a) : nullptr;
    if (a) held = valueAt(lane, from - kTick);
    if (b && a->go != Go::Step && a->value != b->value && a->at < from - kTick - kNear) {
        const CurvePoint guard{ from - kTick, *held, Go::Step };
        plan.from = guard.at;
        if (a->go == Go::Curve) {
            CurvePoint left = *a;
            shapeAs(left, splitCurve(*a, (guard.at - a->at) / (b->at - a->at)).left);
            plan.from = a->at;
            plan.write.push_back(left);
        }
        plan.write.push_back(guard);
    }
    plan.write.insert(plan.write.end(), fresh.begin(), fresh.end());

    // What holds after the range.
    const double at = !fresh.empty() && fresh.back().at < to - kNear ? to : to + kTick;
    if (!fresh.empty()) held = fresh.back().value;
    const CurvePoint* old = under(lane, at);
    if (!old || at > end - kNear) return plan;
    const CurvePoint* next = after(lane, old);
    CurvePoint tail{ at, *valueAt(lane, at), Go::Step };
    const bool there = std::fabs(old->at - at) < kNear;
    if (there) tail = *old;
    else if (next && old->go == Go::Line) tail.go = Go::Line;
    else if (next && old->go == Go::Curve) shapeAs(tail, splitCurve(*old, (at - old->at) / (next->at - old->at)).right);
    if (!there && tail.go == Go::Step && held && std::fabs(*held - tail.value) < 1e-9) return plan;
    plan.to = std::max(plan.to, at + kTick / 2);
    plan.write.push_back(tail);
    return plan;
}

std::vector<CurvePoint> curvePoints(std::vector<CurvePoint> fresh, double from, double to, bool stepped)
{
    if (fresh.empty()) return fresh;
    if (fresh.front().at > from + kNear) fresh.insert(fresh.begin(), CurvePoint{ from, fresh.front().value, Go::Line });
    if (fresh.back().at < to - kNear) fresh.push_back(CurvePoint{ to, fresh.back().value, Go::Line });
    std::vector<CurvePoint> out;
    for (size_t i = 0; i < fresh.size(); ++i) {
        CurvePoint p = fresh[i];
        const CurvePoint* next = i + 1 < fresh.size() ? &fresh[i + 1] : nullptr;
        if (stepped) {
            p.go = Go::Step;
            out.push_back(p);
            continue;
        }
        const bool step = p.go == Go::Step;
        if (step) p.go = Go::Line;
        out.push_back(p);
        if (step && next && next->value != p.value && next->at - kTick > p.at + kNear) out.push_back(CurvePoint{ next->at - kTick, p.value, Go::Line });
    }
    return out;
}

bool nothingElse(const std::vector<CurvePoint>& curve, double from, double to, bool stepped)
{
    const CurvePoint *kept = nullptr, *last = nullptr;
    bool beside = false;
    for (const CurvePoint& p : curve) {
        if (p.at > from - kNear && p.at < to + kNear) {
            last = &p;
            continue;
        }
        const bool guard = std::fabs(p.at - (from - kTick)) < kNear || std::fabs(p.at - (to + kTick)) < kNear;
        if ((!guard && p.at > kNear) || (kept && std::fabs(kept->value - p.value) > 1e-6)) return false;
        kept = &p;
        beside |= guard;
    }
    return !kept || beside || (stepped && last && std::fabs(last->value - kept->value) < 1e-6);
}

bool fadesOut(const std::vector<CurvePoint>& points, double silence)
{
    return !points.empty() && points.back().value <= silence && std::any_of(points.begin(), points.end(), [&](const CurvePoint& p) { return p.value > silence; });
}

bool goesOn(const std::vector<CurvePoint>& curve, double to) { return !curve.empty() && curve.back().at > to + kTick + kNear; }

std::optional<double> leftBehind(const std::vector<CurvePoint>& curve, double to)
{
    const auto next = std::find_if(curve.begin(), curve.end(), [&](const CurvePoint& p) { return p.at > to + kNear; });
    if (next == curve.end() || next->at > to + kTick + kNear) return std::nullopt;
    return next->at;
}

std::optional<double> holdsPast(const std::vector<CurvePoint>& curve, double at)
{
    const auto next = std::find_if(curve.begin(), curve.end(), [&](const CurvePoint& p) { return p.at > at + kNear; });
    if (next == curve.end() || next + 1 == curve.end() || (next + 1)->at - next->at > kTick + kNear) return std::nullopt;
    return next->at;
}

bool samePoints(const std::vector<CurvePoint>& a, const std::vector<CurvePoint>& b)
{
    const auto same = [](const CurvePoint& p, const CurvePoint& q) {
        const auto near = [](double x, double y) { return std::fabs(x - y) < 1e-5; };
        return std::fabs(p.at - q.at) < kNear && near(p.value, q.value) && p.go == q.go && p.ends == q.ends &&
               (p.go != Go::Curve || (near(p.x, q.x) && near(p.y, q.y) && near(p.weight, q.weight)));
    };
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), same);
}

std::vector<CurvePoint> stretch(const std::vector<CurvePoint>& curve, double from, double to)
{
    if (curve.empty()) return {};
    const CurvePoint* a = under(curve, from);
    CurvePoint first{ from, a ? *valueAt(curve, from) : curve.front().value, Go::Line };
    if (const CurvePoint* b = a ? after(curve, a) : nullptr) {
        shapeAs(first, *a);
        first.ends = a->ends;
        if (a->go == Go::Curve && from - a->at > kNear) shapeAs(first, splitCurve(*a, (from - a->at) / (b->at - a->at)).right);
    }
    std::vector<CurvePoint> out{ first };
    for (const CurvePoint& p : curve)
        if (p.at > from + kNear && p.at < to - kNear) out.push_back(p);

    // The segment that arrives at `to`.
    const CurvePoint* l = under(curve, to - kNear * 2);
    const CurvePoint* n = l ? after(curve, l) : nullptr;
    double end = l ? l->value : curve.front().value;
    if (n && n->at > to + kNear) {
        end = *valueAt(curve, to);
        CurvePoint& last = out.back();
        if (last.go == Go::Curve) shapeAs(last, splitCurve(last, (to - last.at) / (n->at - last.at)).left);
    } else if (n && l->go != Go::Step && n->at - l->at > kTick * 1.5) {
        end = n->value;
    }
    out.push_back({ to, end, Go::Line });
    return out;
}

std::vector<CurvePoint> cutOff(const std::vector<CurvePoint>& curve, double limit, bool above, double rest)
{
    std::vector<CurvePoint> out;
    for (size_t i = 0; i < curve.size(); ++i) {
        const CurvePoint& p = curve[i];
        const bool past = above ? p.value > limit : p.value > rest && p.value < limit;
        out.push_back(p);
        if (past) out.back().value = limit;
        const CurvePoint* next = i + 1 < curve.size() ? &curve[i + 1] : nullptr;
        if (!next || p.go == Go::Step || p.ends || (p.value - limit) * (next->value - limit) >= 0) continue;
        if (!above && std::min(p.value, next->value) <= rest) continue;
        const double level = (limit - p.value) / (next->value - p.value);
        double share = level;
        if (p.go == Go::Curve) {
            double lo = 0, hi = 1;
            for (int k = 0; k < 50; ++k) {
                share = (lo + hi) / 2;
                (coordinate(p.y, p.weight, tOfX(p, share)) < level ? lo : hi) = share;
            }
        }
        CurvePoint meets{ p.at + share * (next->at - p.at), limit, Go::Line };
        if (meets.at < p.at + kTick || meets.at > next->at - kTick) continue;       // a jump
        if (p.go == Go::Curve) {
            const Halves h = splitCurve(p, share);
            if (past) shapeAs(meets, h.right);
            else shapeAs(out.back(), h.left);
        }
        if (past) out.back().go = Go::Line;
        out.push_back(meets);
    }
    return out;
}

std::vector<size_t> thinned(const std::vector<CurvePoint>& points, size_t most)
{
    std::vector<size_t> out;
    const size_t n = points.size();
    if (n <= most || most < 4) {
        for (size_t i = 0; i < std::min(n, most); ++i) out.push_back(i);
        return out;
    }
    const size_t stretches = (most - 2) / 2, inner = n - 2;
    out.push_back(0);
    for (size_t s = 0; s < stretches; ++s) {
        const size_t first = 1 + inner * s / stretches, behind = 1 + inner * (s + 1) / stretches;
        if (first >= behind) continue;
        const auto [low, high] = std::minmax_element(points.begin() + (ptrdiff_t)first, points.begin() + (ptrdiff_t)behind,
                                                     [](const CurvePoint& p, const CurvePoint& q) { return p.value < q.value; });
        const size_t i = (size_t)(low - points.begin()), j = (size_t)(high - points.begin());
        out.push_back(std::min(i, j));
        if (i != j) out.push_back(std::max(i, j));
    }
    out.push_back(n - 1);
    return out;
}

Words inShort(const std::vector<Shown>& p)
{
    if (p.empty()) return {};
    const auto [low, high] = std::minmax_element(p.begin(), p.end(), [](const Shown& a, const Shown& b) { return a.value < b.value; });
    if (std::all_of(p.begin(), p.end(), [&](const Shown& s) { return s.text == p[0].text; })) return p[0].text;
    if (p.size() > 4) return say("{0} to {1}, {2} points", low->text, high->text, p.size());
    Words s = p[0].text;
    for (size_t i = 1; i < p.size(); ++i) {
        if (p[i].text == p[i - 1].text) continue;
        if (p[i - 1].step) s = say("{0} then {1}", s, p[i].text);
        else s = p[i].value > p[i - 1].value ? say("{0} rising to {1}", s, p[i].text) : say("{0} falling to {1}", s, p[i].text);
    }
    return s;
}

} // namespace cunductor::requests::curves
