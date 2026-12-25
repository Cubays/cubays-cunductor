// "points", "from" and "to" of a step that writes a curve.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "cunductor/curve.h"
#include "cunductor/json.h"
#include "cunductor/song.h"

namespace cunductor::requests {

struct CurveArgs {
    std::vector<host::CurvePoint> points;       // rising; `value` in the units `value` reads
    double from = 0, to = 0;                    // the range that is replaced, both included
    bool toGiven = false;
};
// value: a value of the client, "" = read, else why it is none. usual: the shape of a point without one.
// "" = `out` is good, else a sentence for the client.
std::string curveArgs(const Json& args, host::Bars& bars, const std::function<std::string(const Json&, double&)>& value, const char* usual, CurveArgs& out);
// "bars 5 to 8", "at bar 5"; open: "from bar 5".
Words rangeText(double from, double to, host::Bars& bars, bool open = false);

} // namespace cunductor::requests
