#include "sampler_values.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include "cunductor/audio_file.h"
#include "cunductor/clean_text.h"
#include "cunductor/texts.h"
#include "names.h"
#include "strip_names.h"

namespace cunductor::requests {
namespace {

using C = host::SamplerControl;
using U = SamplerName::Unit;

constexpr double kSilence = -96;            // dB: as -oo

const std::vector<SamplerName> kNames = {
    { C::RootKey, "Root Key", "Root Key", U::Key, 0, 127, 60 },
    { C::KeyLow, "Key Low", "Key Lo", U::Key, 0, 127, 24 },
    { C::KeyHigh, "Key High", "Key High", U::Key, 0, 127, 96 },
    { C::FixedPitch, "Fixed Pitch", "Fixed Pitch", U::Switch, 0, 1, 0 },
    { C::Octave, "Octave", "Pitch Octave", U::Whole, -5, 5, 0 },
    { C::Coarse, "Coarse", "Pitch Coarse", U::Whole, -12, 12, 0 },
    { C::Fine, "Fine", "Pitch Fine", U::Whole, -100, 100, 0 },
    { C::TriggerMode, "Trigger Mode", "Sample Trigger Mode", U::Choice, 0, 3, 0, "Normal|Reverse|One-Shot|Reverse One-Shot" },
    { C::Start, "Sample Start", "Sample Start", U::Place, 0, 100, 0 },
    { C::End, "Sample End", "Sample End", U::Place, 0, 100, 100 },
    { C::FadeIn, "Fade In", "Sample Fade In", U::Ms, 0, 30000, 0 },
    { C::FadeOut, "Fade Out", "Sample Fade Out", U::Ms, 0, 30000, 0 },
    { C::LoopMode, "Loop Mode", "Sample Loop Mode", U::Choice, 0, 5, 0, "No Loop|Continuous|Alternate|Once|Until Release|Alternate Until Release" },
    { C::LoopStart, "Loop Start", "Sample Loop Start", U::Place, 0, 100, 0 },
    { C::LoopEnd, "Loop End", "Sample Loop End", U::Place, 0, 100, 0 },
    { C::LoopCrossfade, "Loop Crossfade", "Sample Loop Crossfade", U::Percent, 0, 100, 0 },
    { C::Gain, "Gain", "Sample Gain", U::Db, kSilence, 96, 0 },
    { C::Filter, "Filter", "Filter Bypass", U::Switch, 0, 1, 0 },
    { C::FilterType, "Filter Type", "Filter Type", U::Choice, 0, 5, 0, "Tube|Classic|Clip|Bit Red|Rate|Rate KF" },
    { C::FilterShape, "Filter Shape", "Filter Shape", U::Choice, 0, 23, 0,
      "LP24|LP18|LP12|LP6|BP12|BP24|HP6+LP18|HP6+LP12|HP12+LP6|HP18+LP6|HP24|HP18|HP12|HP6|BR12|BR24|BR12+LP6|BR12+LP12|BP12+BR12|HP6+BR12|HP12+BR12|AP|AP+LP6|HP6+AP" },
    { C::Cutoff, "Cutoff", "Filter Cutoff", U::Hz, 10, 22000, 22000 },
    { C::Reso, "Reso", "Filter Resonance", U::Percent, 0, 100, 0 },
    { C::Volume, "Volume", "Level", U::Db, kSilence, 12, 0 },
    { C::Pan, "Pan", "Pan", U::Pan, -100, 100, 0 },
    { C::Attack, "Attack", "", U::Ms, 0, 30000, 0 },
    { C::Decay, "Decay", "", U::Ms, 0, 30000, 250 },
    { C::Sustain, "Sustain", "", U::Percent, 0, 100, 100 },
    { C::Release, "Release", "", U::Ms, 0, 30000, 200 },
    { C::EnvelopeMode, "Envelope Mode", "Amp Env Mode", U::Choice, 0, 4, 0, "Sustain|Loop|One Shot|Sample Loop|Shaper" },
    { C::Voices, "Polyphony", "Polyphony", U::Whole, 2, 128, 32 },
    { C::Mono, "Mono", "Mono", U::Switch, 0, 1, 0 },
};

std::vector<std::string> choicesOf(const SamplerName& n)
{
    std::vector<std::string> all;
    for (const char* c = n.choices; *c;) {
        const char* end = c;
        while (*end && *end != '|') ++end;
        all.emplace_back(c, end);
        c = *end ? end + 1 : end;
    }
    return all;
}

std::string number(double v)
{
    char text[32];
    snprintf(text, sizeof text, "%.2f", v);
    std::string s = text;
    s.erase(s.find_last_not_of('0') + 1);
    if (s.back() == '.') s.pop_back();
    return s == "-0" ? "0" : s;
}

std::string lower(std::string s)
{
    std::erase(s, ' ');
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

// "C2", "f#1", "Eb3", "60".
std::optional<double> keyOf(const std::string& s)
{
    static constexpr int kOn[] = { 9, 11, 0, 2, 4, 5, 7 };      // a to g
    char* end = nullptr;
    if (s.empty()) return std::nullopt;
    if (std::isdigit((unsigned char)s[0])) {
        const long key = std::strtol(s.c_str(), &end, 10);
        return *end ? std::nullopt : std::optional((double)key);
    }
    if (s[0] < 'a' || s[0] > 'g') return std::nullopt;
    size_t at = 1;
    int step = kOn[s[0] - 'a'];
    if (at < s.size() && (s[at] == '#' || s[at] == 'b')) step += s[at++] == '#' ? 1 : -1;
    if (at == s.size()) return std::nullopt;
    const long octave = std::strtol(s.c_str() + at, &end, 10);
    return *end || std::isspace((unsigned char)s[at]) ? std::nullopt : std::optional((octave + 2) * 12.0 + step);
}

std::optional<double> valueOf(const SamplerName& n, const std::string& text, double seconds)
{
    const std::string s = lower(text);
    if (n.unit == U::Key) return keyOf(s);
    if (n.unit == U::Switch) return s == "on" || s == "true" ? std::optional(1.0) : s == "off" || s == "false" ? std::optional(0.0) : std::nullopt;
    if (n.unit == U::Choice) {
        const std::vector<std::string> all = choicesOf(n);
        const auto c = std::find_if(all.begin(), all.end(), [&](const std::string& x) { return alikeNames(x, text); });
        return c == all.end() ? std::nullopt : std::optional((double)(c - all.begin()));
    }
    if (n.unit == U::Pan && (s == "c" || s == "center" || s == "centre")) return 0.0;
    if (n.unit == U::Db && (s == "-oo" || s == "-oodb" || s == "-inf" || s == "-infdb")) return kSilence;
    const bool side = n.unit == U::Pan && (s.starts_with('l') || s.starts_with('r'));
    const char* from = s.c_str() + (side ? 1 : 0);
    char* end = nullptr;
    double v = std::strtod(from, &end);
    if (end == from || !std::isfinite(v) || (side && v < 0)) return std::nullopt;
    const std::string unit = end;
    if (n.unit == U::Pan) return unit.empty() || unit == "%" ? std::optional(s[0] == 'l' ? -v : v) : unit == "l" ? std::optional(-v) : unit == "r" ? std::optional(v) : std::nullopt;
    const bool time = unit == "ms" || unit == "s";
    if (unit == "s") v *= 1000;
    switch (n.unit) {
    case U::Whole: {
        const char* own = n.control == C::Octave ? "octaves" : n.control == C::Coarse ? "semitones" : n.control == C::Fine ? "cents" : "voices";
        const bool fits = unit.empty() || std::string(own).starts_with(unit) || (n.control == C::Coarse && unit == "st") || (n.control == C::Fine && unit == "ct");
        return fits && v == std::floor(v) ? std::optional(v) : std::nullopt;
    }
    case U::Percent: return unit.empty() || unit == "%" ? std::optional(v) : std::nullopt;
    case U::Place: return unit == "%" ? std::optional(v) : time && seconds > 0 ? std::optional(v / 10 / seconds) : std::nullopt;
    case U::Ms: return time ? std::optional(v) : std::nullopt;
    case U::Db: return unit.empty() || unit == "db" ? std::optional(v) : std::nullopt;
    case U::Hz: return unit.empty() || unit == "hz" ? std::optional(v) : unit == "khz" ? std::optional(v * 1000) : std::nullopt;
    default: return std::nullopt;
    }
}

} // namespace

const std::vector<SamplerName>& samplerNames() { return kNames; }

const SamplerName* samplerNamed(std::string_view name)
{
    const auto n = std::find_if(kNames.begin(), kNames.end(), [&](const SamplerName& x) { return alikeNames(x.name, name) || alikeNames(x.parameter, name); });
    return n == kNames.end() || name.empty() ? nullptr : &*n;
}

const SamplerName& samplerNameOf(host::SamplerControl control)
{
    return *std::find_if(kNames.begin(), kNames.end(), [&](const SamplerName& x) { return x.control == control; });
}

bool sameSampler(const SamplerName&, double a, double b) { return std::fabs(a - b) <= 1e-4 * std::max(1.0, std::fabs(a)); }

Words samplerText(const SamplerName& n, double value)
{
    switch (n.unit) {
    case U::Key: return pitchName((int)std::lround(std::clamp(value, 0.0, 127.0)));
    case U::Switch: return value > 0.5 ? say("On") : say("Off");
    case U::Choice: {
        const std::vector<std::string> all = choicesOf(n);
        const size_t i = (size_t)std::max(0L, std::lround(value));
        return i < all.size() ? all[i] : std::to_string(i);
    }
    case U::Whole: return number(value);
    case U::Percent:
    case U::Place: return number(value) + " %";
    case U::Pan: return std::fabs(value) < 0.005 ? "C" : (value < 0 ? "L" : "R") + number(std::fabs(value));
    case U::Ms: return value < 1000 ? number(value) + " ms" : number(value / 1000) + " s";
    case U::Db: return value <= kSilence ? "-oo" : number(value) + " dB";
    case U::Hz: return number(value) + " Hz";
    }
    return {};
}

SamplerMeant samplerMeant(const SamplerName& n, const std::string& text, double seconds)
{
    const std::optional<double> v = valueOf(n, text, seconds);
    if (v && *v >= n.min && *v <= n.max + 1e-9) return { std::min(*v, n.max), {}, {} };
    SamplerMeant none{ std::nullopt, {}, Json::array() };
    const std::string name = n.name;
    if (n.unit == U::Choice) {
        none.why = '"' + name + "\" cannot be \"" + text + "\". \"choices\" has what it can be.";
        for (const std::string& c : choicesOf(n)) none.choices.push(c);
    } else if (n.unit == U::Switch) {
        none.why = '"' + name + "\" is \"On\" or \"Off\", not \"" + text + "\".";
    } else {
        none.why = '"' + name + "\" goes from \"" + samplerText(n, n.min).en() + "\" to \"" + samplerText(n, n.max).en() + "\", not \"" + text + "\"." +
                   (n.unit == U::Place ? " A time in the sound will do too, with its unit: \"0.25 s\"." : n.unit == U::Ms ? " Say the unit too, \"ms\" or \"s\"." : "");
    }
    return none;
}

std::string nameOfFile(const std::string& file)
{
    const std::u8string s = pathOf(file).filename().u8string();
    return panel::cleanText(std::string(s.begin(), s.end()), 200);
}

bool sameOnDisk(const std::string& a, const std::string& b)
{
    std::error_code ec;
    return !a.empty() && !b.empty() && std::filesystem::equivalent(pathOf(a), pathOf(b), ec) && !ec;
}

Json samplerShort(uint64_t track)
{
    const std::optional<host::SamplerSound> sound = host::samplerSound(track);
    if (!sound) return Json();
    Json j = Json::object().set("sound", sound->file.empty() ? Json() : Json(nameOfFile(sound->file)));
    if (sound->missing) j.set("missing", true);
    if (sound->file.empty()) return j;
    if (const std::optional<double> root = host::samplerValue(track, C::RootKey)) j.set("root_key", samplerText(samplerNameOf(C::RootKey), *root).en());
    return j;
}

Json samplerWhole(uint64_t track)
{
    const std::optional<host::SamplerSound> sound = host::samplerSound(track);
    if (!sound) return Json();
    Json j = Json::object().set("file", sound->file.empty() ? Json() : Json(sound->file));
    if (sound->missing) j.set("missing", true);
    if (sound->seconds > 0) j.set("seconds", std::round(sound->seconds * 1000) / 1000);
    Json values = Json::array();
    for (const SamplerName& n : kNames)
        if (const std::optional<double> v = host::samplerValue(track, n.control)) values.push(Json::array().push(n.name).push(samplerText(n, *v).en()));
    j.set("values", std::move(values));
    if (host::samplerEnvelopeDrawn(track)) j.set("envelope_drawn", true);
    return j;
}

} // namespace cunductor::requests
