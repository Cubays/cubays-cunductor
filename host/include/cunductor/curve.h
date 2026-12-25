// One point of a controller lane or of an automation curve, and how the value goes on from it to the next one.
#pragma once

namespace cunductor::host {

enum class Go {
    Step,           // it holds until the next point
    Line,           // a straight line to it
    Curve,          // a curve to it: x, y, weight
};

struct CurvePoint {
    double at = 0;              // quarter notes from the start of the project
    double value = 0;           // 0..1, as Cubase keeps it
    Go go = Go::Step;
    float x = 0.5f, y = 0.5f, weight = 1;   // of a curve: its control point, 0..1 of the way in time and in value
    bool ends = false;          // of automation: no value from here to the next point
};

} // namespace cunductor::host
