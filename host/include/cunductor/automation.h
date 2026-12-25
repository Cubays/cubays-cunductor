// The automation curves of tracks, sends and plug-in parameters. UI thread. Writing only within an edit, see song.h.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/curve.h"
#include "cunductor/song.h"

namespace cunductor::host {

std::string automationMissing();        // "" = curves can be read and written here, else why not
bool automationCanCurve();              // Go::Curve can be written

// CuAutoKind
enum class CurveKind { Volume = 1, Pan = 2, Mute = 3, SendLevel = 4, SendOn = 5, Parameter = 6 };

// Which value. Of a parameter the plug-in and its parameter; everything else is the channel of a track, or `device` when
// there is no track (an output).
struct CurveTarget {
    CurveKind kind = CurveKind::Volume;
    uint64_t track = 0;
    uint64_t device = 0;                // the core's: the plug-in, or the channel as curvesOf gives it
    int send = 0;                       // from 0
    uint32_t param = 0;                 // VST3 ParamID
};
// The same value, whichever way it was named.
bool sameCurve(const CurveTarget& a, const CurveTarget& b);

struct Lane {
    int points = 0;
    bool stepped = false;               // a switch or a list: every point holds
    bool readOn = false, writeOn = false;
    bool muted = false;                 // the lane is muted in the track list
    double value = 0;                   // the present one, 0..1
    Words locked;                       // why it cannot be written now, "" = it can
};
// None = Cubase does not answer for this value; `why` says why, in words for him, without a full stop.
std::optional<Lane> readLane(const CurveTarget& target, Words* why = nullptr);
// The curves of a track that have points. others: curves with points that have no CurveTarget, EQ and the like.
std::vector<CurveTarget> curvesOf(uint64_t track, int* others = nullptr);
// From `from` to `to`, both included, from the left.
std::vector<CurvePoint> curvePoints(const CurveTarget& target, double from, double to);
// What the curve gives at a place, 0..1; without points the present value.
std::optional<double> curveValue(const CurveTarget& target, double at);
std::optional<double> normOfDb(const CurveTarget& target, double db);
std::optional<double> dbOfNorm(const CurveTarget& target, double norm);

enum class After { Keep, Hold, Nothing };       // CuAutoAfter
struct Written {
    double from = 0, to = 0;            // every point that was taken out or put in lies in here
};
Outcome replacePoints(const CurveTarget& target, double from, double to, const std::vector<CurvePoint>& points, After after, Written& written);
bool setRead(const CurveTarget& target, bool on);       // no edit needed

} // namespace cunductor::host
