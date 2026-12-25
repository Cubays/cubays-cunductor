// The only file that calls the core service cubays.exp.automation.
#include "cunductor/automation.h"

#include <cubays/service_automation.h>

#include <algorithm>

#include "cunductor/texts.h"
#include "arrange_api.h"
#include "internal.h"
#include "plugins_api.h"

namespace cunductor::host {
namespace {

const CuAutomationApi* U = nullptr;
std::string g_missing = "Cunductor has not started";

CuTrack handle(uint64_t track) { return (CuTrack)(uintptr_t)track; }

CuAutoTarget of(const CurveTarget& t)
{
    CuAutoTarget out{ sizeof out, (int32_t)t.kind };
    out.device = t.kind == CurveKind::Parameter ? plugins::standing(t.device) : t.track ? 0 : t.device;
    out.number = t.send;
    out.paramId = t.param;
    out.track = handle(t.track);
    return out;
}

Words whyNot(int status)
{
    switch (status) {
    case CU_AUTO_CANNOT: return say("Cubase does not automate this value on this track");
    case CU_AUTO_WRITING: return say("Cubase is writing this curve right now: Write is on and the project plays");
    case CU_AUTO_NO_CURVES: return say("curved segments cannot be written in this Cubase version");
    case CU_ARR_LOCKED: return say("the curve or its track is locked or frozen in Cubase");
    default: return outcome(status).why;
    }
}

} // namespace

std::string automationMissing() { return g_missing; }

void startAutomation(const CuHost* h)
{
    U = cuGetAutomationApi(h);
    g_missing.clear();
    if (!U) g_missing = "the Cubays core cannot read and write automation in this Cubase version";
#define NEED(fn) \
    if (U && !CU_SVC_HAS_FN(CuAutomationApi, U, fn)) { U = nullptr; g_missing = "the automation service of this Cubays core has no " #fn; }
    NEED(laneInfo)
    NEED(laneList)
    NEED(pointList)
    NEED(valueAt)
    NEED(normOfDb)
    NEED(dbOfNorm)
    NEED(pointsReplace)
    NEED(setSwitches)
#undef NEED
}

bool automationCanCurve() { return U && (U->flags & CU_AUTO_CAN_CURVE); }

bool sameCurve(const CurveTarget& a, const CurveTarget& b)
{
    if (a.kind != b.kind) return false;
    if (a.kind == CurveKind::Parameter) return a.device == b.device && a.param == b.param;
    const bool send = a.kind == CurveKind::SendLevel || a.kind == CurveKind::SendOn;
    return (a.track || b.track ? a.track == b.track : a.device == b.device) && (!send || a.send == b.send);
}

std::optional<Lane> readLane(const CurveTarget& target, Words* why)
{
    const CuAutoTarget t = of(target);
    CuAutoLane l{ sizeof l };
    const int status = U ? U->laneInfo(&t, &l) : CU_ARR_FAILED;
    if (status != CU_ARR_OK) {
        if (why) *why = U ? whyNot(status) : Words(g_missing);
        return std::nullopt;
    }
    return Lane{ l.points, l.stepped != 0, l.readOn != 0, l.writeOn != 0, l.muted != 0, l.value, l.writable == CU_ARR_OK ? Words() : whyNot(l.writable) };
}

std::vector<CurveTarget> curvesOf(uint64_t track, int* others)
{
    if (others) *others = 0;
    if (!U || !track) return {};
    std::vector<CuAutoTarget> list;
    int n = 16;                 // enough for most tracks: then one call says it all
    do {
        list.assign((size_t)n, {});
        list[0].structSize = sizeof(CuAutoTarget);
        n = U->laneList(handle(track), list.data(), n, others);
    } while (n > (int)list.size());
    list.resize((size_t)std::max(n, 0));
    std::vector<CurveTarget> out;
    for (const CuAutoTarget& t : list) out.push_back({ (CurveKind)t.kind, track, plugins::known(t.device), t.number, t.paramId });
    return out;
}

std::vector<CurvePoint> curvePoints(const CurveTarget& target, double from, double to)
{
    const CuAutoTarget t = of(target);
    const int n = U ? U->pointList(&t, from, to, nullptr, 0) : 0;
    if (n <= 0) return {};
    std::vector<CuAutoPoint> list((size_t)n);
    list.resize((size_t)std::clamp(U->pointList(&t, from, to, list.data(), n), 0, n));
    CuAutoLane l{ sizeof l };
    const bool stepped = U->laneInfo(&t, &l) == CU_ARR_OK && l.stepped;
    std::vector<CurvePoint> out;
    out.reserve(list.size());
    for (const CuAutoPoint& p : list) {
        const Go go = stepped ? Go::Step : p.flags & CU_AUTO_POINT_CURVED ? Go::Curve : Go::Line;
        out.push_back({ p.ppq, p.value, go, p.curveX, p.curveY, p.curveWeight, (p.flags & CU_AUTO_POINT_ENDS) != 0 });
    }
    return out;
}

std::optional<double> curveValue(const CurveTarget& target, double at)
{
    const CuAutoTarget t = of(target);
    double v = 0;
    return U && U->valueAt(&t, at, &v) == CU_ARR_OK ? std::optional(v) : std::nullopt;
}

std::optional<double> normOfDb(const CurveTarget& target, double db)
{
    const CuAutoTarget t = of(target);
    double v = 0;
    return U && U->normOfDb(&t, db, &v) == CU_ARR_OK ? std::optional(v) : std::nullopt;
}

std::optional<double> dbOfNorm(const CurveTarget& target, double norm)
{
    const CuAutoTarget t = of(target);
    double v = 0;
    return U && U->dbOfNorm(&t, std::clamp(norm, 0.0, 1.0), &v) == CU_ARR_OK ? std::optional(v) : std::nullopt;
}

Outcome replacePoints(const CurveTarget& target, double from, double to, const std::vector<CurvePoint>& points, After after, Written& written)
{
    // Two points at one place are a jump. The core takes them only with nothing kept beside the range: the ends go first, and then
    // what lies between them.
    const bool jumps = std::adjacent_find(points.begin(), points.end(), [](const CurvePoint& a, const CurvePoint& b) { return b.at <= a.at; }) != points.end();
    if (jumps && after != After::Nothing && points.back().at > points[points.size() - 2].at) {
        const Outcome ends = replacePoints(target, from, to, { points.front(), points.back() }, after, written);
        if (!ends.ok) return ends;
        const Written around = written;
        const Outcome all = replacePoints(target, from, (points[points.size() - 2].at + points.back().at) / 2, { points.begin(), points.end() - 1 }, After::Nothing, written);
        written = { std::min(written.from, around.from), std::max(written.to, around.to) };
        return all;
    }
    if (!U) return { false, g_missing };
    static_assert((int)After::Keep == CU_AUTO_AFTER_KEEP && (int)After::Hold == CU_AUTO_AFTER_HOLD && (int)After::Nothing == CU_AUTO_AFTER_NOTHING);
    const CuAutoTarget t = of(target);
    std::vector<CuAutoPoint> list(points.size());
    for (size_t i = 0; i < points.size(); ++i) {
        const CurvePoint& p = points[i];
        list[i] = { p.at, p.value, 0, 0, 0, p.ends ? (uint32_t)CU_AUTO_POINT_ENDS : 0u };
        if (p.go != Go::Curve) continue;
        list[i].flags |= CU_AUTO_POINT_CURVED;
        list[i].curveX = p.x;
        list[i].curveY = p.y;
        list[i].curveWeight = p.weight;
    }
    CuAutoWritten w{ sizeof w };
    const int status = U->pointsReplace(H, &t, from, to, list.data(), (int)list.size(), (int)after, &w);
    if (status != CU_ARR_OK) return { false, whyNot(status) };
    written = { w.fromPpq, w.toPpq };
    return { true, {} };
}

bool setRead(const CurveTarget& target, bool on)
{
    const CuAutoTarget t = of(target);
    return U && U->setSwitches(H, &t, on ? 1 : 0, -1) == CU_ARR_OK;
}

} // namespace cunductor::host
