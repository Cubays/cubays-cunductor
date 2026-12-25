#include "processes.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "cunductor/counted.h"
#include "cunductor/texts.h"

namespace cunductor::requests {
namespace {

using Process = host::SoundProcess;
using Kind = Process::Kind;
using Way = host::FadeShape::Way;

struct Named {
    Kind kind;
    const char* name;           // for the client
    const char* value;          // the key of Process::value, NULL = it has none
    double low, high;           // what Cubase takes
    const char* needs;          // told when the value is missing or outside
} constexpr kKinds[] = {
    { Kind::Reverse, "reverse", nullptr, 0, 0, nullptr },
    { Kind::Gain, "gain", "db", -120, 24, "\"gain\" needs \"db\", from -120 to 24: below 0 is softer." },
    { Kind::Normalize, "normalize", "db", -60, 0, "\"normalize\" needs \"db\", the peak it comes to, or \"lufs\", the loudness, from -60 to 0." },
    { Kind::Silence, "silence", nullptr, 0, 0, nullptr },
    { Kind::InvertPhase, "invert_phase", nullptr, 0, 0, nullptr },
    { Kind::RemoveDc, "remove_dc", nullptr, 0, 0, nullptr },
    { Kind::StereoFlip, "stereo_flip", nullptr, 0, 0, nullptr },
    { Kind::FadeIn, "fade_in", nullptr, 0, 0, nullptr },
    { Kind::FadeOut, "fade_out", nullptr, 0, 0, nullptr },
    { Kind::Envelope, "envelope", nullptr, 0, 0, nullptr },
    { Kind::Resample, "resample", "hz", 1000, 384000, "\"resample\" needs \"hz\", the new sample rate, from 1000 to 384000." },
    { Kind::TimeStretch, "time_stretch", "factor", 0.1, 10, "\"time_stretch\" needs \"factor\", from 0.1 to 10: 2 is twice as long." },
    { Kind::PitchShift, "pitch_shift", "semitones", -24, 24, "\"pitch_shift\" needs \"semitones\", from -24 to 24, for example 0.5 for 50 cents." },
};
constexpr const char* kSides[] = { "both", "left", "right" };
constexpr const char* kFlips[] = { "swap", "left_to_both", "right_to_both", "merge", "subtract" };
constexpr const char* kFlipsShown[] = { "L/R", "L", "R", "L+R", "L-R" };
constexpr struct { Way way; const char* name; } kWays[] = { { Way::Lines, "lines" }, { Way::Spline, "spline" }, { Way::Damped, "damped" } };

const Named* named(Kind k)
{
    const auto n = std::find_if(std::begin(kKinds), std::end(kKinds), [&](const Named& n) { return n.kind == k; });
    return n == std::end(kKinds) ? nullptr : n;
}
bool isDrawn(Kind k) { return k == Kind::FadeIn || k == Kind::FadeOut || k == Kind::Envelope; }
double rounded(double v) { return std::round(v * 1e3) / 1e3 + 0.0; }

template <class E, size_t N> bool oneOf(const Json& given, const char* const (&names)[N], E& out)
{
    for (size_t i = 0; i < N; ++i)
        if (given.str() == names[i]) return out = (E)i, true;
    return given.isNull();
}

std::string shapeOf(const Json& given, Kind kind, host::FadeShape& out)
{
    if (given["points"].isNull() && kind != Kind::Envelope) out.points = kind == Kind::FadeIn ? std::vector<std::pair<double, double>>{ { 0, 0 }, { 1, 1 } } : std::vector<std::pair<double, double>>{ { 0, 1 }, { 1, 0 } };
    for (const Json& p : given["points"].items()) {
        const std::vector<Json>& v = p.items();
        const double x = v.size() == 2 ? v[0].numberOr(-1) : -1, y = v.size() == 2 ? v[1].numberOr(-1) : -1;
        if (!(x >= 0 && x <= 1 && y >= 0 && y <= 1) || (!out.points.empty() && x < out.points.back().first + 1e-6)) return "\"points\" are [x, y], both from 0 to 1, x rising.";
        out.points.emplace_back(x, y);
    }
    if (out.points.size() < 2 || out.points.front().first != 0 || out.points.back().first != 1) return "It needs \"points\", the first one at x 0, the last one at x 1.";
    const std::string way = given["way"].isNull() ? kWays[0].name : given["way"].str();
    for (const auto& w : kWays)
        if (way == w.name) return out.way = w.way, std::string();
    return "\"way\" is \"lines\", \"spline\" or \"damped\".";
}

Json toJson(const Process& p)
{
    Json j = Json::object();
    const Named* const n = named(p.kind);
    if (!n) return std::move(j.set("do", "other").set("name", p.name).set("plugin", p.plugin));
    j.set("do", n->name);
    if (n->value) j.set(p.loudness ? "lufs" : n->value, rounded(p.value));
    if (p.kind == Kind::InvertPhase && p.side != Process::Side::Both) j.set("channel", kSides[(size_t)p.side]);
    if (p.kind == Kind::StereoFlip) j.set("flip", kFlips[(size_t)p.flip]);
    if (!p.algorithm.empty()) j.set("algorithm", p.algorithm);
    if (!isDrawn(p.kind)) return j;
    Json points = Json::array();
    for (const auto& [x, y] : p.shape.points) points.push(Json::array().push(rounded(x)).push(rounded(y)));
    const char* way = "other";
    for (const auto& w : kWays)
        if (w.way == p.shape.way) way = w.name;
    return std::move(j.set("points", std::move(points)).set("way", way));
}

std::string number(const char* form, double v)
{
    char text[40];
    snprintf(text, sizeof text, form, rounded(v));
    return text;
}

} // namespace

std::string processOf(const Json& given, host::SoundProcess& out)
{
    const auto n = std::find_if(std::begin(kKinds), std::end(kKinds), [&](const Named& n) { return given["do"].str() == n.name; });
    if (n == std::end(kKinds)) {
        std::string all;
        for (const Named& k : kKinds) all += std::string(all.empty() ? "\"" : ", \"") + k.name + '"';
        return "\"do\" is one of " + all + '.';
    }
    out.kind = n->kind;
    if (n->value) {
        out.loudness = n->kind == Kind::Normalize && !given["lufs"].isNull();
        if (out.loudness && !given["db"].isNull()) return n->needs;
        const Json& value = given[out.loudness ? "lufs" : n->value];
        out.value = value.numberOr(NAN);
        if (!(out.value >= n->low && out.value <= n->high)) return n->needs;
    }
    if (n->kind == Kind::InvertPhase && !oneOf(given["channel"], kSides, out.side)) return "\"channel\" is \"left\" or \"right\"; left out: both.";
    if (n->kind == Kind::StereoFlip && !oneOf(given["flip"], kFlips, out.flip)) return "\"flip\" is \"swap\", \"left_to_both\", \"right_to_both\", \"merge\" or \"subtract\".";
    if (n->kind == Kind::TimeStretch || n->kind == Kind::PitchShift) out.algorithm = given["algorithm"].str();
    return isDrawn(n->kind) ? shapeOf(given, n->kind, out.shape) : std::string();
}

Json processList(const std::vector<host::SoundProcess>& all)
{
    Json list = Json::array();
    for (const Process& p : all) {
        Json j = toJson(p);
        if (p.off) j.set("off", true);
        if (p.notDone) j.set("not_in_the_sound", true);
        list.push(std::move(j));
    }
    return list;
}

Words textOf(const host::SoundProcess& p)
{
    switch (p.kind) {
    case Kind::Reverse: return say("Reverse");
    case Kind::Gain: return say("Gain {0}", number("%+.4g dB", p.value));
    case Kind::Normalize: return say("Normalize {0}", number(p.loudness ? "%.4g LUFS" : "%.4g dB", p.value));
    case Kind::Silence: return say("Silence");
    case Kind::InvertPhase: return p.side == Process::Side::Both ? say("Invert Phase") : say("Invert Phase ({0})", p.side == Process::Side::Left ? "L" : "R");
    case Kind::RemoveDc: return say("Remove DC Offset");
    case Kind::StereoFlip: return say("Stereo Flip ({0})", kFlipsShown[(size_t)p.flip]);
    case Kind::FadeIn: return say("Fade In");
    case Kind::FadeOut: return say("Fade Out");
    case Kind::Envelope: return say("Envelope");
    case Kind::Resample: return say("Resample {0}", number("%.6g Hz", p.value));
    case Kind::TimeStretch: return say("Time Stretch {0}", number("%.6g%%", p.value * 100));
    case Kind::PitchShift: return say("Pitch Shift {0}", number("%+.4g", p.value));
    case Kind::Other: break;
    }
    return p.name;
}

Words textOf(const std::vector<host::SoundProcess>& all)
{
    Words text;
    for (const Process& p : all) text = text.empty() ? textOf(p) : say(texts::kComma, text, textOf(p));
    return text;
}

bool same(const host::SoundProcess& a, const host::SoundProcess& b)
{
    return a.kind == b.kind && std::fabs(a.value - b.value) < 1e-3 && a.loudness == b.loudness && a.side == b.side && a.flip == b.flip && (a.algorithm == b.algorithm || a.algorithm.empty() || b.algorithm.empty()) &&
           a.shape.way == b.shape.way && std::equal(a.shape.points.begin(), a.shape.points.end(), b.shape.points.begin(), b.shape.points.end(), [](const auto& p, const auto& q) {
               return std::fabs(p.first - q.first) < 1e-3 && std::fabs(p.second - q.second) < 1e-3;
           });
}

} // namespace cunductor::requests
