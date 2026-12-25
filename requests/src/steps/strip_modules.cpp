#include "strip_modules.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>

#include "strip_names.h"

namespace cunductor::requests {
namespace {

constexpr char kSwitch[] = "Off|On";

constexpr ModuleValue kNoiseGate[] = {
    { "Threshold", "dB", -60, 0, "-20 dB" }, { "Range", "dB", -100, 0, "-oo" }, { "Attack", "ms", 0.1, 1000, "1 ms" }, { "Release", "ms", 10, 1000, "150 ms" },
    { "Auto Release", kSwitch, 0, 0, "Off" }, { "Hold", "ms", 0, 2000, "1 ms" }, { "Analysis", "%", 0, 100, "80 %" }, { "SCOn", kSwitch, 0, 0, "On" }, { "SCMonitor", kSwitch, 0, 0, "Off" },
    { "FilterType", "Low Pass|Band Pass|High Pass", 0, 0, "Band Pass" }, { "FilterFreq", "Hz", 50, 20000, "500 Hz" }, { "Q-Factor", "", 0.001, 10, "0.1" }, { "Live", kSwitch, 0, 0, "Off" },
};
constexpr ModuleValue kStandard[] = {
    { "Threshold", "dB", -60, 0, "-20 dB" }, { "Ratio", ":1", 1, 8, "2:1" }, { "Attack", "ms", 0.1, 100, "1 ms" }, { "Release", "ms", 10, 1000, "500 ms" }, { "Auto Release", kSwitch, 0, 0, "Off" },
    { "Hold", "ms", 0, 5000, "1 ms" }, { "MakeUp", "dB", 0, 24, "0 dB" }, { "AutoMakeUp", kSwitch, 0, 0, "On" }, { "SoftKnee", kSwitch, 0, 0, "On" }, { "Analysis", "%", 0, 100, "80 %" },
    { "High Ratio", kSwitch, 0, 0, "Off" }, { "DryMix", "%", 0, 100, "0 %" }, { "Live", kSwitch, 0, 0, "Off" },
};
constexpr ModuleValue kTube[] = {
    { "Drive", "dB", 1, 6, "1 dB" }, { "Character", "%", 0, 100, "0 %" }, { "Input Gain", "dB", -24, 48, "0 dB" }, { "High Ratio", kSwitch, 0, 0, "Off" }, { "Attack Time", "ms", 0.1, 100, "1 ms" },
    { "Release Time", "ms", 10, 1000, "500 ms" }, { "Auto Release", kSwitch, 0, 0, "Off" }, { "Output Gain", "dB", -12, 12, "0 dB" }, { "Mix", "%", 0, 100, "50 %" }, { "SCOn", kSwitch, 0, 0, "Off" },
    { "SCMonitor", kSwitch, 0, 0, "Off" }, { "FilterType", "lowpass|bandpass|highpass", 0, 0, "bandpass" }, { "FilterFreq", "Hz", 50, 20000, "500 Hz" }, { "Q-Factor", "", 0.01, 10, "0.1" },
};
constexpr ModuleValue kVintage[] = {
    { "Input Gain", "dB", -24, 48, "0 dB" }, { "Attack Mode", "1|2", 0, 0, "1" }, { "Attack Time", "ms", 0.1, 100, "1 ms" }, { "Release Time", "ms", 10, 1000, "500 ms" },
    { "Auto Release", kSwitch, 0, 0, "Off" }, { "Ratio", "2.0|4.0|8.0|20.0", 0, 0, "2.0" }, { "Mix", "", 0, 100, "100" }, { "Output Gain", "dB", -48, 24, "0 dB" },
};
constexpr ModuleValue kDeEsser[] = {
    { "Reduction", "dB", 0, 10, "4 dB" }, { "Threshold", "dB", -50, 0, "-25 dB" }, { "Release", "ms", 1, 1000, "150 ms" }, { "Auto Threshold", kSwitch, 0, 0, "On" }, { "LowFreq", "Hz", 20, 20000, "4500 Hz" },
    { "HighFreq", "Hz", 20, 20000, "15000 Hz" }, { "Solo", kSwitch, 0, 0, "Off" }, { "Diff", kSwitch, 0, 0, "Off" }, { "SCOn", kSwitch, 0, 0, "Off" }, { "SCMonitor", kSwitch, 0, 0, "Off" },
    { "SCFreq", "Hz", 25, 20000, "150 Hz" }, { "SCQ", "", 0.5, 10, "1.0" }, { "Live", kSwitch, 0, 0, "Off" },
};
constexpr ModuleValue kShaper[] = { { "Attack Gain", "dB", -20, 20, "0 dB" }, { "Attack Length", "ms", 5, 200, "60 ms" }, { "Release Gain", "dB", -20, 20, "0 dB" }, { "Output", "dB", -24, 12, "0 dB" } };
constexpr ModuleValue kMagneto[] = {
    { "Saturation", "%", 0, 100, "0 %" }, { "Dual", kSwitch, 0, 0, "Off" }, { "HF-Adjust", "dB", -6, 6, "0 dB" }, { "HF-On", kSwitch, 0, 0, "On" }, { "Output", "dB", -24, 12, "0 dB" }, { "OverSampling", kSwitch, 0, 0, "On" },
    { "Freq-Low", "Hz", 20, 20000, "150 Hz" }, { "Freq-High", "Hz", 20, 20000, "5 kHz" }, { "Solo", kSwitch, 0, 0, "Off" }, { "Sat-On", kSwitch, 0, 0, "On" },
};
constexpr ModuleValue kTape[] = {
    { "Drive", "dB", 0, 24, "0 dB" }, { "Dual", kSwitch, 0, 0, "Off" }, { "Auto Gain", kSwitch, 0, 0, "On" }, { "LF", "dB", -3, 3, "0 dB" }, { "HF", "Hz", 12000, 20000, "20000 Hz" }, { "Output", "dB", -24, 12, "0 dB" },
    { "OverSampling", kSwitch, 0, 0, "Off" },
};
constexpr ModuleValue kTubeSaturation[] = {
    { "Drive", "dB", 1, 12, "3 dB" }, { "LF", "dB", -6, 0, "0 dB" }, { "HF", "dB", -6, 6, "0 dB" }, { "Output", "dB", -24, 12, "0 dB" }, { "OverSampling", kSwitch, 0, 0, "Off" },
};
constexpr ModuleValue kBrickwall[] = {
    { "Threshold", "dB", -20, 0, "-3 dB" }, { "Release", "ms", 3, 1000, "5 ms" }, { "Auto Release", kSwitch, 0, 0, "Off" }, { "Link", kSwitch, 0, 0, "On" }, { "Oversample", kSwitch, 0, 0, "Off" },
};
constexpr ModuleValue kMaximizer[] = {
    { "SoftClipper", kSwitch, 0, 0, "On" }, { "Optimize", "%", 0, 100, "25 %" }, { "Modern Mode", "0|1", 0, 0, "0" }, { "Release", "ms", 1, 1000, "100 ms" }, { "Recover", "%", 0, 100, "50 %" }, { "Mix", "%", 0, 100, "50 %" },
    { "Output", "dB", -24, 6, "-6 dB" },
};
constexpr ModuleValue kLimiter[] = { { "Input", "dB", -24, 24, "0 dB" }, { "Output", "dB", -24, 6, "0 dB" }, { "Release", "ms", 0.1, 1000, "500 ms" }, { "Auto Release", kSwitch, 0, 0, "Off" } };

constexpr StripModule kModules[] = {
    { "gate", "Noise Gate", kNoiseGate },
    { "compressor", "Standard Compressor", kStandard },
    { "compressor", "Tube Compressor", kTube },
    { "compressor", "VintageCompressor", kVintage },
    { "tools", "DeEsser", kDeEsser },
    { "tools", "EnvelopeShaper", kShaper },
    { "saturation", "Magneto II", kMagneto },
    { "saturation", "Tape Saturation", kTape },
    { "saturation", "Tube Saturation", kTubeSaturation },
    { "limiter", "Brickwall Limiter", kBrickwall },
    { "limiter", "Maximizer", kMaximizer },
    { "limiter", "Standard Limiter", kLimiter },
};

bool isList(const ModuleValue& v) { return v.min == 0 && v.max == 0; }

std::string number(double v)
{
    char buf[32];
    snprintf(buf, sizeof buf, "%g", v);
    return buf;
}
std::string canBe(const ModuleValue& v)
{
    if (!isList(v)) return number(v.min) + " to " + number(v.max) + (*v.unit == ':' || !*v.unit ? "" : " ") + v.unit;
    std::string all = v.unit;
    for (size_t at; (at = all.find('|')) != std::string::npos;) all.replace(at, 1, ", ");
    return all;
}
// "2.5 kHz" is 2500, "-oo" is as far down as it goes.
std::optional<double> numberIn(const std::string& text, const ModuleValue& v)
{
    const size_t from = text.find_first_not_of(' ');
    if (from != std::string::npos && text.compare(from, 3, "-oo") == 0) return v.min;
    char* end = nullptr;
    const double n = std::strtod(text.c_str(), &end);
    if (end == text.c_str()) return std::nullopt;
    while (*end == ' ') ++end;
    return (*end == 'k' || *end == 'K') && std::isalpha((unsigned char)end[1]) ? n * 1000 : n;
}

} // namespace

std::span<const StripModule> stripModuleList() { return kModules; }

const StripModule* moduleCalled(const std::string& name)
{
    const auto m = std::find_if(std::begin(kModules), std::end(kModules), [&](const StripModule& x) { return alikeNames(x.name, name); });
    return m == std::end(kModules) ? nullptr : m;
}

std::string whyNot(const StripModule& module, const std::string& name, const std::string& text)
{
    const auto v = std::find_if(module.values.begin(), module.values.end(), [&](const ModuleValue& x) { return alikeNames(x.name, name); });
    if (v == module.values.end()) return std::string(module.name) + " has no value called \"" + name + "\". \"choices\" has those it has.";
    bool fits = false;
    if (isList(*v)) {
        const std::string all = std::string(v->unit) + '|';
        for (size_t from = 0, to; (to = all.find('|', from)) != std::string::npos; from = to + 1) {
            const std::string one = all.substr(from, to - from);
            const bool aNumber = std::isdigit((unsigned char)one[0]) && (one + text).find('/') == std::string::npos;       // 1/4 is a note
            fits |= alikeNames(one, text) || (aNumber && std::strtod(text.c_str(), nullptr) == std::strtod(one.c_str(), nullptr));
        }
    } else if (const std::optional<double> n = numberIn(text, *v)) {
        fits = *n >= v->min - 1e-9 && *n <= v->max + 1e-9;
    }
    return fits ? "" : '"' + std::string(v->name) + "\" of " + module.name + " can be " + canBe(*v) + '.';
}

std::string valueName(const StripModule& module, const std::string& name)
{
    const auto v = std::find_if(module.values.begin(), module.values.end(), [&](const ModuleValue& x) { return alikeNames(x.name, name); });
    return v == module.values.end() ? name : v->name;
}

Json valuesOf(const StripModule& module)
{
    Json all = Json::array();
    for (const ModuleValue& v : module.values) all.push(Json::array().push(v.name).push(canBe(v)).push(v.starts));
    return all;
}

} // namespace cunductor::requests
