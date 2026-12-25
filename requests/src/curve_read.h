// The controllers of parts and the automation of tracks and parameters, for the reading requests.
#pragma once
#include <cstdint>
#include <optional>
#include <string>

#include "cunductor/automation.h"
#include "cunductor/json.h"
#include "cunductor/parameter.h"
#include "cunductor/song.h"

namespace cunductor::requests {

// What a part has from `from` to before `to`, one entry for each controller and channel. wanted: the client's "controller",
// which gets its points too; null = none. Null = it has none, or they cannot be read here.
Json controllersRead(uint64_t part, double from, double to, const Json& wanted, host::Bars& bars);
// The curve of the value has points, Read is on and the lane is not muted: what is read of it is then the curve at the cursor,
// and a value set by hand does not stay.
bool curveMoves(const host::CurveTarget& target);
std::string movedText(const std::string& text);         // of a value that a curve moves, so that nobody takes it for one the user has set
// Onto a track's row of the project: "automation", ["volume", "send 1", "p-7 parameter 44"], the curves that have points, and
// into each mixer value of it that a curve moves, that it is one at the cursor.
void curvesOnto(Json& row, uint64_t track);
// Into the answer of "plugin": the same for its parameters.
void curvesOntoParameters(Json& reply, const std::string& plugin);
// {"curves":[..]} of one track; `curve`, one of the names above, gets its points too. at: each also gets "value_at", what it
// gives there.
Json automationRead(uint64_t track, bool midi, const std::string& curve, host::Bars& bars, std::optional<double> at);
// {"points",..,"list"} of one parameter; null = no curve with points.
Json parameterCurve(const host::ParameterPlace& place, host::Bars& bars);

} // namespace cunductor::requests
