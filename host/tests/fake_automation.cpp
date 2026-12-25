// "cubays.exp.automation" over the made-up project: the curves lie on the tracks, so the history has them; Read does not.
// A volume of dB d lies at (d + 120) / 132. A kept range gets a point one tick before and after it, as the real one makes.
#include <cmath>
#include <utility>

#include "fake_state.h"

namespace cunductor::host {
namespace {

constexpr double kTick = 1.0 / 480, kNear = 1e-5;

FakeCubase::Track* trackOfTarget(const CuAutoTarget& t)
{
    uint64_t channel = t.device;
    if (t.kind == CU_AUTO_PARAMETER) {
        const FakeCubase::Device* d = deviceOf(t.device);
        if (!d) return nullptr;
        channel = d->channel;
    } else if (!channel) {
        return F->track(of(t.track));
    }
    for (FakeCubase::Track& track : F->tracks)
        if (track.channel == channel) return &track;
    return nullptr;
}
bool matches(const FakeCubase::Curve& c, const CuAutoTarget& t)
{
    return c.kind == t.kind && (t.kind == CU_AUTO_PARAMETER ? c.device == t.device && c.param == t.paramId : c.number == t.number);
}
FakeCubase::Curve* curveOf(FakeCubase::Track& track, const CuAutoTarget& t)
{
    for (FakeCubase::Curve& c : track.curves)
        if (matches(c, t)) return &c;
    return nullptr;
}
bool stepped(const CuAutoTarget& t)
{
    const FakeCubase::Device* d = t.kind == CU_AUTO_PARAMETER ? deviceOf(t.device) : nullptr;
    const bool list = d && std::any_of(d->params.begin(), d->params.end(), [&](const auto& p) { return p.id == t.paramId && !p.choices.empty(); });
    return list || t.kind == CU_AUTO_MUTE || t.kind == CU_AUTO_SEND_ON;
}
std::string readKey(const FakeCubase::Track& track, const CuAutoTarget& t)
{
    if (t.kind == CU_AUTO_PARAMETER) return "plug-in " + std::to_string(t.device);
    const bool send = t.kind == CU_AUTO_SEND_LEVEL || t.kind == CU_AUTO_SEND_ON;
    return (send ? "send " + std::to_string(t.number) + " of " : "channel ") + std::to_string(track.channel);
}
double present(const FakeCubase::Track& track, const CuAutoTarget& t)
{
    const FakeCubase::Channel& c = F->channels[track.channel];
    if (t.kind == CU_AUTO_VOLUME) return c.midi ? (c.volume + 1) / 128 : std::max(0.0, (c.volume + 120) / 132);
    if (t.kind == CU_AUTO_PAN) return c.midi ? (c.pan + 64) / 127 : 0.5 + c.pan / 200;
    if (t.kind == CU_AUTO_PARAMETER) return valueOf(*deviceOf(t.device), t.paramId);
    if (t.kind == CU_AUTO_SEND_LEVEL) return std::max(0.0, (c.sends[(size_t)t.number].level + 120) / 132);
    return (t.kind == CU_AUTO_MUTE ? c.mute : c.sends[(size_t)t.number].on) ? 1 : 0;
}
double valueAt(const std::vector<FakeCubase::Point>& p, double at, bool holds, double empty)
{
    if (p.empty()) return empty;
    if (at <= p.front().at) return p.front().value;
    for (size_t i = 1; i < p.size(); ++i)
        if (at < p[i].at) return holds ? p[i - 1].value : p[i - 1].value + (p[i].value - p[i - 1].value) * (at - p[i - 1].at) / (p[i].at - p[i - 1].at);
    return p.back().value;
}

CuAutoTarget targetOf(uint64_t channel, const FakeCubase::Curve& c) { return { sizeof(CuAutoTarget), c.kind, c.kind == CU_AUTO_PARAMETER ? c.device : channel, c.number, c.param }; }
void put(uint64_t channel, const FakeCubase::Curve& of, double v)
{
    FakeCubase::Channel& c = F->channels[channel];
    if (of.kind == CU_AUTO_VOLUME) c.volume = c.midi ? std::round(v * 128 - 1) : v <= 0 ? -255 : v * 132 - 120;
    else if (of.kind == CU_AUTO_PAN) c.pan = c.midi ? std::round(v * 127 - 64) : (v - 0.5) * 200;
    else if (of.kind == CU_AUTO_MUTE) c.mute = v >= 0.5;
    else if (of.kind == CU_AUTO_SEND_LEVEL) c.sends[(size_t)of.number].level = v <= 0 ? -255 : v * 132 - 120;
    else if (of.kind == CU_AUTO_SEND_ON) c.sends[(size_t)of.number].on = v >= 0.5;
    else if (FakeCubase::Device* d = deviceOf(of.device)) setValue(*d, of.param, v);
}
int curveValue(const CuAutoTarget* t, double at, double* out)
{
    FakeCubase::Track* track = trackOfTarget(*t);
    if (!track) return CU_ARR_GONE;
    const FakeCubase::Curve* c = curveOf(*track, *t);
    *out = valueAt(c ? c->points : std::vector<FakeCubase::Point>(), at, stepped(*t), present(*track, *t));
    return CU_ARR_OK;
}

int laneInfo(const CuAutoTarget* t, CuAutoLane* out)
{
    FakeCubase::Track* track = trackOfTarget(*t);
    if (!track) return CU_ARR_GONE;
    if (t->kind != CU_AUTO_PARAMETER && F->channels[track->channel].midi && (t->kind == CU_AUTO_SEND_LEVEL || t->kind == CU_AUTO_SEND_ON)) return CU_AUTO_CANNOT;
    const FakeCubase::Curve* c = curveOf(*track, *t);
    out->exists = c != nullptr;
    out->points = c ? (int)c->points.size() : 0;
    out->stepped = stepped(*t);
    out->readOn = F->readOn.count(readKey(*track, *t)) != 0;
    out->writeOn = 0;
    out->writable = track->locked ? CU_ARR_LOCKED : CU_ARR_OK;
    out->openEnds = out->combined = 0;
    out->muted = c && c->muted;
    out->value = present(*track, *t);
    return CU_ARR_OK;
}
int laneList(CuTrack t, CuAutoTarget* out, int cap, int* others)
{
    const FakeCubase::Track* track = F->track(of(t));
    if (others) *others = 0;
    if (!track) return CU_ARR_GONE;
    int n = 0;
    for (const FakeCubase::Curve& c : track->curves) {
        if (c.points.empty()) continue;
        if (out && n < cap) out[n] = { sizeof(CuAutoTarget), c.kind, c.kind == CU_AUTO_PARAMETER ? c.device : track->channel, c.number, c.param, t };
        ++n;
    }
    return n;
}
int pointList(const CuAutoTarget* t, double from, double to, CuAutoPoint* out, int cap)
{
    if (!(from >= 0 && to >= from && to <= 1e7)) return CU_ARR_BAD_ARG;      // as the core: no position beyond that
    FakeCubase::Track* track = trackOfTarget(*t);
    if (!track) return CU_ARR_GONE;
    int n = 0;
    if (const FakeCubase::Curve* c = curveOf(*track, *t))
        for (const FakeCubase::Point& p : c->points) {
            if (p.at < from - kNear || p.at > to + kNear) continue;
            if (out && n < cap) out[n] = { p.at, p.value, p.x, p.y, p.weight, p.flags };
            ++n;
        }
    return n;
}
int normOfDb(const CuAutoTarget* t, double db, double* out)
{
    if (t->kind != CU_AUTO_VOLUME && t->kind != CU_AUTO_SEND_LEVEL) return CU_ARR_WRONG_KIND;
    *out = db <= -255 ? 0 : std::clamp((db + 120) / 132, 0.0, 1.0);
    return CU_ARR_OK;
}
int dbOfNorm(const CuAutoTarget* t, double norm, double* out)
{
    if (t->kind != CU_AUTO_VOLUME && t->kind != CU_AUTO_SEND_LEVEL) return CU_ARR_WRONG_KIND;
    *out = norm <= 0 ? -255 : norm * 132 - 120;
    return CU_ARR_OK;
}
int pointsReplace(const CuHost*, const CuAutoTarget* t, double from, double to, const CuAutoPoint* points, int count, int after, CuAutoWritten* written)
{
    if (!F->open) return CU_ARR_NO_EDIT;
    if (F->refused) return CU_ARR_ROLLED_BACK;
    FakeCubase::Track* track = trackOfTarget(*t);
    int status = F->refuse ? std::exchange(F->refuse, 0) : !track ? CU_ARR_GONE : track->locked ? CU_ARR_LOCKED : CU_ARR_OK;
    for (int i = 0; status == CU_ARR_OK && i < count; ++i)
        if (points[i].ppq < from - kNear || points[i].ppq > to + kNear || (i && points[i].ppq <= points[i - 1].ppq && after != CU_AUTO_AFTER_NOTHING)) status = CU_ARR_OUT_OF_RANGE;
    if (status != CU_ARR_OK) {
        F->refused = status;
        if (!F->stuck) F->tracks = F->before;
        return status;
    }
    FakeCubase::Curve* c = curveOf(*track, *t);
    if (!c) {
        track->curves.push_back({ t->kind, t->kind == CU_AUTO_PARAMETER ? t->device : 0, t->number, t->paramId });
        c = &track->curves.back();
    }
    const std::vector<FakeCubase::Point> old = c->points;
    const double empty = present(*track, *t);
    if (old.empty()) c->before = empty;
    std::vector<FakeCubase::Point> fresh;
    for (int i = 0; i < count; ++i) fresh.push_back({ points[i].ppq, points[i].value, points[i].flags, points[i].curveX, points[i].curveY, points[i].curveWeight });
    if (after != CU_AUTO_AFTER_NOTHING) {
        const auto has = [&](double a, double b) { return std::any_of(old.begin(), old.end(), [&](const auto& p) { return p.at > a - kNear && p.at < b - kNear; }); };
        if (old.empty() && from > kNear) fresh.insert(fresh.begin(), { 0, empty });
        // A switch holds its value anyway: no point is needed beside it.
        const bool holds = stepped(*t) && (old.empty() || old.front().at < from - kNear);
        const bool back = stepped(*t) && count && std::fabs(points[count - 1].value - valueAt(old, to + kTick, true, empty)) < 1e-9;
        if (from - kTick > kNear && !holds && !has(from - kTick, from)) fresh.insert(fresh.begin() + (old.empty() ? 1 : 0), { from - kTick, valueAt(old, from - kTick, stepped(*t), empty) });
        if ((after == CU_AUTO_AFTER_KEEP || !count) && !back && to < projectLength() - kNear && !has(to + 2 * kNear, to + kTick + 2 * kNear)) fresh.push_back({ to + kTick, valueAt(old, to + kTick, stepped(*t), empty) });
    }
    written->fromPpq = written->toPpq = 0;
    bool any = false;
    const auto touched = [&](double at) {
        written->fromPpq = any ? std::min(written->fromPpq, at) : at;
        written->toPpq = any ? std::max(written->toPpq, at) : at;
        any = true;
    };
    written->removed = (int)std::erase_if(c->points, [&](const FakeCubase::Point& p) {
        const bool in = p.at >= from - kNear && p.at <= to + kNear;
        if (in) touched(p.at);
        return in;
    });
    for (const FakeCubase::Point& p : fresh) touched(p.at), c->points.push_back(p);
    written->added = (int)fresh.size();
    std::stable_sort(c->points.begin(), c->points.end(), [](const auto& a, const auto& b) { return a.at < b.at; });
    return CU_ARR_OK;
}
int setSwitches(const CuHost*, const CuAutoTarget* t, int read, int)
{
    FakeCubase::Track* track = trackOfTarget(*t);
    if (!track) return CU_ARR_GONE;
    if (F->open) return CU_ARR_BUSY;
    if (read == 1) F->readOn.insert(readKey(*track, *t));
    if (read == 0) F->readOn.erase(readKey(*track, *t));
    return CU_ARR_OK;
}

} // namespace

bool curveMoves(const FakeCubase::Track& track, const FakeCubase::Curve& c)
{
    return !c.points.empty() && !c.muted && F->readOn.count(readKey(track, targetOf(track.channel, c)));
}

double curveAt(const FakeCubase::Curve& c, double at) { return valueAt(c.points, at, c.kind == CU_AUTO_MUTE || c.kind == CU_AUTO_SEND_ON, 0); }

void followCurves()
{
    for (const auto& [channel, c] : std::exchange(F->backSoon, {})) put(channel, c, c.before);
    for (const FakeCubase::Track& track : F->tracks)
        for (const FakeCubase::Curve& c : track.curves)
            if (curveMoves(track, c)) put(track.channel, c, valueAt(c.points, F->cursor, stepped(targetOf(track.channel, c)), 0));
}

void fakeAutomation(CuAutomationApi& a)
{
    a = { CU_AUTOMATION_API_VERSION, sizeof a };
    a.flags = CU_AUTO_CAN_CURVE;
    a.laneInfo = laneInfo;
    a.laneList = laneList;
    a.pointList = pointList;
    a.valueAt = curveValue;
    a.normOfDb = normOfDb;
    a.dbOfNorm = dbOfNorm;
    a.pointsReplace = pointsReplace;
    a.setSwitches = setSwitches;
}

} // namespace cunductor::host
