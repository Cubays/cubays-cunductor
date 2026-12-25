// An automation curve moves its value with the cursor. What the value is meanwhile says nothing about him, and when the curve is
// gone it stands wherever the curve had it last, unless it is set back.
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "../curve_values.h"
#include "thing.h"

namespace cunductor::requests {

enum class Curve {
    No,         // it is where somebody has put it
    Rests,      // nothing moves it now, but it stands where the curve is at the cursor: Read was switched off
    Moves,
};
Curve curveAt(const host::CurveTarget& value);
// What a step sets and a curve moves: for TaskDraft::sets.
std::string valueKey(const ThingRef& track, host::CurveKind kind, int send = 0);
std::string valueKey(uint64_t plugin, uint32_t parameter);
host::CurveTarget ofChannel(host::CurveKind kind, uint64_t channel, int send = 0);
bool curvesMove(uint64_t track, uint64_t plugin);       // any parameter of this plug-in

// Of a plug-in whose settings are other ones than the step has left; "" = then he has changed them.
Words settingsMoved(const ThingRef& track, uint64_t plugin, const std::string& name);

Words underCurve();        // why a value stays then

// The value below a curve that a step writes.
class UnderCurve {
public:
    explicit UnderCurve(std::optional<host::ParameterPlace> parameter) : parameter_(std::move(parameter)) {}

    void note(const host::CurveTarget& t);      // right before the curve is written
    void look(const host::CurveTarget& t);      // right before it goes back: whether he has moved the value himself, with Read off
    // The curve is gone: the value goes where it was, his stays his. True = that had to be written. It is tried once.
    bool settle(const host::CurveTarget& t);
    bool there(const host::CurveTarget& t) const;       // nothing is left to be done
    std::optional<double> offFrom(const host::CurveTarget& t) const { return aim(t); }      // else: where it should be

    // For a step that writes the curve. Where the value was before a curve had it is kept in memory, and comes back when
    // a step takes the last point. All three after note().
    // old and now: all points of the curve before and after the step has written it.
    void wrote(const host::CurveTarget& t, const std::vector<host::CurvePoint>& old, const std::vector<host::CurvePoint>& now);
    void emptied(const host::CurveTarget& t, const std::vector<host::CurvePoint>& old);     // the step has taken the last point
    bool comeBack(const host::CurveTarget& t);          // after the commit; true = the value is where it was

private:
    std::optional<double> read(const host::CurveTarget& t) const;
    std::optional<double> aim(const host::CurveTarget& t) const;
    bool write(const host::CurveTarget& t, double v);

    std::optional<host::ParameterPlace> parameter_;
    std::optional<double> before_, his_;    // none = another curve had it, or it cannot be read
    std::optional<double> set_, left_;      // what comeBack sets, and where the last point left the value
    bool had_ = false;                      // the curve had the value when the step was about to write
    bool tried_ = false;
};

} // namespace cunductor::requests
