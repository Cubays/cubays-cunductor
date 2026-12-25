#include "under_curve.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>
#include <utility>

#include "cunductor/host.h"
#include "cunductor/mixer.h"
#include "cunductor/routing.h"
#include "cunductor/song_track.h"
#include "cunductor/texts.h"
#include "cunductor/transport.h"
#include "../curve_math.h"
#include "curve_read.h"

namespace cunductor::requests {
namespace {

using host::CurveKind;
using host::CurveTarget;

uint64_t channelOf(const CurveTarget& t) { return t.track ? host::channelOf(t.track) : t.device; }

std::optional<host::MixValue> mixerValue(CurveKind k)
{
    if (k == CurveKind::Volume) return host::MixValue::Volume;
    if (k == CurveKind::Pan) return host::MixValue::Pan;
    return k == CurveKind::Mute ? std::optional(host::MixValue::Mute) : std::nullopt;
}

// As finely as the steps on these values tell them apart. Far down a fader has no finer positions.
bool same(CurveKind k, double a, double b)
{
    const bool level = k == CurveKind::Volume || k == CurveKind::SendLevel;
    return std::fabs(a - b) < (k == CurveKind::Parameter ? 1e-6 : level && std::min(a, b) < -90 ? 0.04 : 0.002);
}

// By project and value, see UnderCurve::keep.
using Key = std::tuple<uint64_t, CurveKind, uint64_t, int, uint32_t>;
Key keyIn(const CurveTarget& t) { return { host::project(), t.kind, t.kind == CurveKind::Parameter ? t.device : channelOf(t), t.send, t.param }; }
struct BeforeCurve {
    double value;
    std::vector<host::CurvePoint> left;         // the curve as a step of ours last wrote it
};
std::map<Key, BeforeCurve>& beforeCurves()
{
    static std::map<Key, BeforeCurve> values;
    return values;
}
// A curve that shares no point with what was written is another one: nothing is known about what was below it.
bool sameStill(const std::vector<host::CurvePoint>& curve, const std::vector<host::CurvePoint>& written)
{
    return std::any_of(curve.begin(), curve.end(), [&](const host::CurvePoint& p) {
        return std::any_of(written.begin(), written.end(), [&](const host::CurvePoint& q) { return std::fabs(p.at - q.at) < curves::kNear && std::fabs(p.value - q.value) < 1e-3; });
    });
}

} // namespace

Curve curveAt(const CurveTarget& t)
{
    const std::optional<host::Lane> lane = host::readLane(t);
    if (!lane || !lane->points) return Curve::No;
    if (curveMoves(t)) return Curve::Moves;
    if (lane->stepped) return Curve::No;            // of two values it has one or the other: that says nothing
    const std::optional<host::Transport> now = host::readTransport();
    const std::optional<double> curve = now ? host::curveValue(t, now->ppq) : std::nullopt;
    return curve && std::fabs(*curve - lane->value) < 1e-3 ? Curve::Rests : Curve::No;
}

std::string valueKey(const ThingRef& track, CurveKind kind, int send) { return keyOf(track) + ' ' + std::to_string((int)kind) + ' ' + std::to_string(send); }
std::string valueKey(uint64_t plugin, uint32_t parameter) { return std::to_string(plugin) + ' ' + std::to_string(parameter); }

CurveTarget ofChannel(CurveKind kind, uint64_t channel, int send)
{
    CurveTarget t;
    t.kind = kind;
    t.device = channel;
    t.send = send;
    return t;
}

bool curvesMove(uint64_t track, uint64_t plugin)
{
    const std::vector<CurveTarget> all = host::curvesOf(track);
    return std::any_of(all.begin(), all.end(), [&](const CurveTarget& t) { return t.kind == CurveKind::Parameter && t.device == plugin && curveAt(t) == Curve::Moves; });
}

Words settingsMoved(const ThingRef& track, uint64_t plugin, const std::string& name)
{
    return track && curvesMove(track->handle, plugin) ? shorter("automation moves the settings of " + name + ", so it cannot be told whether they were changed", say("automation moves the settings of {0}", name)) : Words();
}

Words underCurve()
{
    return shorter("automation controls this value now: what it is at the cursor is not the value a put back is about. It can go back when the curve is gone or Read is off", say("automation controls this value now"));
}

void UnderCurve::note(const CurveTarget& t)
{
    his_.reset();
    set_.reset();
    const Curve curve = curveAt(t);
    had_ = curve != Curve::No;
    before_ = curve == Curve::Moves ? std::nullopt : read(t);
}

void UnderCurve::wrote(const CurveTarget& t, const std::vector<host::CurvePoint>& old, const std::vector<host::CurvePoint>& now)
{
    if (old.empty()) {
        if (before_ && !now.empty()) beforeCurves()[keyIn(t)] = { *before_, now };
        return;
    }
    const auto found = beforeCurves().find(keyIn(t));
    if (found != beforeCurves().end() && !now.empty() && sameStill(old, found->second.left)) found->second.left = now;
}

void UnderCurve::emptied(const CurveTarget& t, const std::vector<host::CurvePoint>& old)
{
    const auto found = had_ ? beforeCurves().find(keyIn(t)) : beforeCurves().end();
    left_ = read(t);
    if (found != beforeCurves().end() && left_ && sameStill(old, found->second.left)) set_ = found->second.value;
}

bool UnderCurve::comeBack(const CurveTarget& t)
{
    const std::optional<double> now = set_ ? read(t) : std::nullopt;
    if (!now || same(t.kind, *now, *set_)) return now.has_value();
    if (!same(t.kind, *now, *left_)) return false;              // a later step, or he, has set it since
    const std::optional<host::Lane> lane = host::readLane(t);
    return lane && !lane->writeOn && write(t, *set_);
}

void UnderCurve::look(const CurveTarget& t)
{
    his_.reset();
    tried_ = false;
    if (before_ && curveAt(t) == Curve::No)
        if (const std::optional<double> now = read(t); now && !same(t.kind, *now, *before_) && !(set_ && same(t.kind, *now, *set_))) his_ = now;
}

std::optional<double> UnderCurve::aim(const CurveTarget& t) const
{
    if (!before_ || curveAt(t) == Curve::Moves) return std::nullopt;
    const std::optional<double> now = read(t), to = his_ ? his_ : before_;
    return !now || same(t.kind, *now, *to) ? std::nullopt : to;
}

bool UnderCurve::there(const CurveTarget& t) const { return !aim(t); }

bool UnderCurve::settle(const CurveTarget& t)
{
    const std::optional<double> to = std::exchange(tried_, true) ? std::nullopt : aim(t);
    // With Write on it would be recorded as a new curve while he plays.
    const std::optional<host::Lane> lane = to ? host::readLane(t) : std::nullopt;
    return lane && !lane->writeOn && write(t, *to);
}

std::optional<double> UnderCurve::read(const CurveTarget& t) const
{
    if (const auto which = mixerValue(t.kind)) {
        host::MixState s;
        const uint64_t channel = channelOf(t);
        return channel && host::readMix(channel, *which, s) == host::MixRead::Ok ? std::optional(s.value) : std::nullopt;
    }
    if (t.kind == CurveKind::Parameter) return parameter_ ? host::readParameter(*parameter_).value : std::nullopt;
    const uint64_t channel = channelOf(t);
    const std::optional<host::Send> s = channel ? host::readSend(channel, t.send) : std::nullopt;
    if (!s) return std::nullopt;
    return t.kind == CurveKind::SendLevel ? s->level : s->on ? 1.0 : 0.0;
}

bool UnderCurve::write(const CurveTarget& t, double v)
{
    host::resetMergeWindow();
    // A VCA fader and the mute of a group take others along that this curve need not have moved: they stay as they are.
    if (const auto which = mixerValue(t.kind)) return host::writeMix(channelOf(t), *which, v, true).how == host::MixWrite::Done;
    if (t.kind == CurveKind::Parameter) return host::beginEdit(*parameter_) && host::performEdit(*parameter_, v) && host::endEdit(*parameter_);
    host::SendChange c;
    if (t.kind == CurveKind::SendLevel) c.level = v;
    else c.on = v != 0;
    return host::writeSend(channelOf(t), t.send, c).how == host::ChainWritten::How::Done;
}

} // namespace cunductor::requests
