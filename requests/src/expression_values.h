// One Note Expression as he and the client write it: Volume in dB, Tuning in semitones, the rest from 0 to 1, or from -1 to 1 where
// the middle is nothing. Cubase keeps all of them as 0..1.
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "curve_math.h"
#include "cunductor/expression.h"
#include "cunductor/json.h"
#include "cunductor/words.h"

namespace cunductor::requests {

struct ExpressionValue {
    host::ExpressionKey key;
    std::string name;                       // "Volume", "CC 11 Expression"
    bool bipolar = false, once = false, stepped = false;

    // A value of the client. "" = `out` is it, else why it is none, without a full stop.
    std::string read(const Json& j, double& out) const;
    Words text(double exact) const;
    Json json(double exact) const;
    std::string range() const;              // "dB, up to 12; \"-oo\" is silence"
    Words inShort(const std::vector<host::ExpressionPoint>& points) const;         // points as simplified() gives them
};
ExpressionValue expressionValue(const host::ExpressionKey& key, const std::vector<host::Expression>& offered);
// "CC 11", "pitch bend", "aftertouch", "poly pressure", or what the instrument calls one of its own.
std::optional<host::ExpressionKey> expressionNamed(const std::string& name, const std::vector<host::Expression>& offered);

// Cubase makes a line of many points. Here it is a line again.
std::vector<host::ExpressionPoint> simplified(const std::vector<host::ExpressionPoint>& points);
// [[position, value, shape], ..] at most so many of the simplified ones; `unit`: the quarter notes a position counts in.
Json expressionPoints(const std::vector<host::ExpressionPoint>& simplified, const ExpressionValue& value, double unit, size_t most);

} // namespace cunductor::requests
