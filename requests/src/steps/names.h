// How a step names a track and a plug-in, for him and for the client: never two of them alike.
#pragma once
#include <string>
#include <vector>

#include "cunductor/json.h"
#include "cunductor/parameter.h"
#include "cunductor/song.h"
#include "cunductor/track_names.h"
#include "cunductor/words.h"

namespace cunductor::requests {

// "Vox", or where that is not enough "Vox (2nd of 3, row 12)". The row is the "position" of cunductor_project.
Words trackLabel(const std::string& name, const host::TrackNames::Spot& spot);
// "Comp (insert 3)". The number is the "slot" of cunductor_project, for the rack its place in "rack_instruments".
Words pluginLabel(const host::ParameterPlace& p);
// "C3" for 60, as Cubase calls it.
std::string pitchName(int pitch);
// "bar 5", "bars 5 to 8".
Words barRange(int first, int last);
// The same for two places in the project, "bar 5 beat 3 to bar 7 beat 1" where they are not on bar lines.
Words barsOf(double start, double end, host::Bars& bars);
// From a bar and a beat of the client. "" = `out` is the place, else why it is none, without a full stop.
std::string readPlace(const Json& bar, const Json& beat, host::Bars& bars, double& out);
// Whole bars of the client, the last one included; "to" may be missing: then it is the first one. The same answer.
struct BarRange {
    host::Bar first, last;
    double start = 0, end = 0;      // not past the end of the project
};
std::string readBars(const Json& from, const Json& to, host::Bars& bars, BarRange& out);
// The tracks that are in a render although nobody named them, and why. "Bass, Lead and 3 more: Cubase plays ..."
std::string alsoHeard(const std::vector<uint64_t>& tracks);

} // namespace cunductor::requests
