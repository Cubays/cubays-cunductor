#include "expression_values.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "cunductor/counted.h"
#include "cunductor/texts.h"

namespace cunductor::requests {
namespace {

using host::ExpressionKind;
using host::ExpressionPoint;

constexpr double kLineGap = 0.07;           // quarter notes between two points of a line: 10 ms at 400 bpm
constexpr double kOnLine = 0.002;
constexpr double kMostDb = 12.0412;
constexpr double kSemitones = 120;          // from the middle to either end

double rounded(double v, double steps) { return std::round(v * steps) / steps + 0.0; }
std::string number(double v, int places)
{
    char text[32];
    snprintf(text, sizeof text, "%.*f", places, v + 0.0);
    std::string s = text;
    if (s.find('.') != std::string::npos) {
        while (s.back() == '0') s.pop_back();
        if (s.back() == '.') s.pop_back();
    }
    return s == "-0" ? "0" : s;
}
bool sameName(const std::string& a, const std::string& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](unsigned char x, unsigned char y) { return tolower(x) == tolower(y); });
}
double dbOf(double exact) { return 20 * std::log10(4 * exact); }

} // namespace

std::string ExpressionValue::range() const
{
    if (key == host::kVolumeExpression) return "in dB up to 12, 0 is as without it, \"-oo\" is silence";
    if (key == host::kTuningExpression) return "in semitones, -120 to 120, 0 is as without it";
    return bipolar ? "from -1 to 1, 0 is the middle" : "from 0 to 1";
}

std::string ExpressionValue::read(const Json& j, double& out) const
{
    double v = j.numberOr(NAN);
    const bool db = key == host::kVolumeExpression, tuning = key == host::kTuningExpression;
    if (j.isString()) {                     // "-6 dB", "+2 semitones"
        const std::string& s = j.str();
        if (db && (s == "-oo" || s == "-oo dB")) return out = 0, std::string();
        char* end = nullptr;
        v = std::strtod(s.c_str(), &end);
        while (*end == ' ') ++end;
        if (end == s.c_str() || !(!*end || (db && sameName(end, "dB")) || (tuning && std::string(end).starts_with("semitone")))) v = NAN;
    }
    const std::string why = "a value of " + name + " is " + range();
    if (!std::isfinite(v)) return why;
    if (db) {
        if (v > kMostDb + 1e-3) return why;
        out = std::min(std::pow(10, v / 20) / 4, 1.0);
        return {};
    }
    const double most = tuning ? kSemitones : 1;
    if (v > most || v < (bipolar || tuning ? -most : 0)) return why;
    out = tuning ? 0.5 + v / (2 * kSemitones) : bipolar ? 0.5 + v / 2 : v;
    return {};
}

Words ExpressionValue::text(double exact) const
{
    if (key == host::kVolumeExpression) return exact < 1e-6 ? "-oo dB" : number(dbOf(exact), 1) + " dB";
    if (key == host::kTuningExpression) {
        const double v = rounded((exact - 0.5) * 2 * kSemitones, 100);
        return say(texts::kCount, (v > 0 ? "+" : "") + number(v, 2), nounFor(std::fabs(v) == 1 ? 1 : 2, say("semitone")));
    }
    if (!bipolar) return number(exact, 2);
    const double v = (exact - 0.5) * 2;
    return (v >= 0.005 ? "+" : "") + number(v, 2);
}

Json ExpressionValue::json(double exact) const
{
    if (key == host::kVolumeExpression) return exact < 1e-6 ? Json("-oo") : Json(rounded(dbOf(exact), 100));
    if (key == host::kTuningExpression) return rounded((exact - 0.5) * 2 * kSemitones, 1000);
    return rounded(bipolar ? (exact - 0.5) * 2 : exact, 1e4);
}

Words ExpressionValue::inShort(const std::vector<ExpressionPoint>& points) const
{
    std::vector<curves::Shown> all;
    for (const ExpressionPoint& p : points) all.push_back({ text(p.value), p.value, !p.line });
    return curves::inShort(all);
}

ExpressionValue expressionValue(const host::ExpressionKey& key, const std::vector<host::Expression>& offered)
{
    if (key.kind != ExpressionKind::Instrument) {
        const auto kind = (host::ControllerKind)key.kind;
        return { key, key.kind == ExpressionKind::PolyPressure ? "Poly Pressure" : curves::controllerName(kind, key.number), key.kind == ExpressionKind::PitchBend, false, key.kind == ExpressionKind::Cc && curves::isSwitchController(key.number) };
    }
    for (const host::Expression& e : offered)
        if (e.key == key) return { key, e.name, e.bipolar, e.once, e.stepped };
    // Written for another instrument.
    const char* const usual[] = { "Volume", "Pan", "Tuning", "Vibrato", "Expression", "Brightness" };
    return { key, key.number >= 0 && key.number < 6 ? usual[key.number] : "Expression " + std::to_string(key.number), key.number == 1 || key.number == 2 };
}

std::optional<host::ExpressionKey> expressionNamed(const std::string& name, const std::vector<host::Expression>& offered)
{
    for (const bool shorter : { false, true })
        for (const host::Expression& e : offered)
            if (sameName(name, shorter ? e.shortName : e.name) && !name.empty()) return e.key;
    if (sameName(name, "pitch bend") || sameName(name, "pitch_bend")) return host::ExpressionKey{ ExpressionKind::PitchBend, 0 };
    if (sameName(name, "aftertouch")) return host::ExpressionKey{ ExpressionKind::Aftertouch, 0 };
    if (sameName(name, "poly pressure") || sameName(name, "poly_pressure")) return host::ExpressionKey{ ExpressionKind::PolyPressure, 0 };
    if (name.size() > 2 && sameName(name.substr(0, 2), "cc")) {
        char* end = nullptr;
        const long cc = std::strtol(name.c_str() + 2, &end, 10);
        // "CC 11 Expression", as the answers have it, too.
        if (end != name.c_str() + 2 && (!*end || *end == ' ') && cc >= 0 && cc <= 127) return host::ExpressionKey{ ExpressionKind::Cc, (int)cc };
    }
    return std::nullopt;
}

std::vector<ExpressionPoint> simplified(const std::vector<ExpressionPoint>& p)
{
    std::vector<ExpressionPoint> out;
    size_t i = 0;
    while (i < p.size()) {
        // As far as a line reaches from here. Its last point is where the next one goes on.
        size_t end = i;
        double low = -INFINITY, high = INFINITY;                // the slopes that go near every point so far
        for (size_t j = i + 1; j < p.size() && p[j].at - p[j - 1].at <= kLineGap; ++j) {
            const double way = p[j].at - p[i].at, slope = (p[j].value - p[i].value) / way;
            if (slope < low || slope > high) break;
            low = std::max(low, (p[j].value - p[i].value - kOnLine) / way);
            high = std::min(high, (p[j].value - p[i].value + kOnLine) / way);
            end = j;
        }
        const bool line = end >= i + 3 && std::fabs(p[end].value - p[i].value) > 1e-6;
        out.push_back({ p[i].at, p[i].value, line });
        if (!line) ++i;
        else if (end + 1 == p.size()) return out.push_back({ p[end].at, p[end].value }), out;
        else i = end;
    }
    return out;
}

Json expressionPoints(const std::vector<ExpressionPoint>& points, const ExpressionValue& value, double unit, size_t most)
{
    std::vector<host::CurvePoint> all;
    for (const ExpressionPoint& p : points) all.push_back({ p.at, p.value });
    Json list = Json::array();
    for (const size_t i : curves::thinned(all, most)) {
        Json one = Json::array().push(rounded(points[i].at / unit, 1e4)).push(value.json(points[i].value));
        if (!points[i].line && i + 1 < points.size()) one.push("step");
        list.push(std::move(one));
    }
    return list;
}

} // namespace cunductor::requests
