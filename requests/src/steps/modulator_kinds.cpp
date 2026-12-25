#include "modulator_kinds.h"

#include <algorithm>
#include <iterator>

#include "strip_names.h"

namespace cunductor::requests {
namespace {

constexpr char kSwitch[] = "Off|On";
constexpr char kSync[] = "Frequency|Note";
constexpr char kRetrigger[] = "Free|Sync to Project Start|MIDI", kRetriggerNoMidi[] = "Free|Sync to Project Start";
// How long one cycle or step is, in bars and parts of a bar; T = triplet, D = dotted.
constexpr char kNotes[] = "16|12|8|7|6|5|4|3|2|1|1/2|1/4|1/8|1/16|1/32|1/1T|1/2T|1/4T|1/8T|1/16T|1/32T|1/1D|1/2D|1/4D|1/8D|1/16D|1/32D";
constexpr char kNotesTo64[] = "16|12|8|7|6|5|4|3|2|1|1/2|1/4|1/8|1/16|1/32|1/64|1 T|1/2 T|1/4 T|1/8 T|1/16 T|1/32 T|1/64 T|1/2 D|1/4 D|1/8 D|1/16 D|1/32 D|1/64 D";
constexpr char kNotesOfSteps[] = "1|1/2|1/4|1/8|1/16|1/32|1/64|1/128|1/256|1T|1/2T|1/4T|1/8T|1/16T|1/32T|1/64T|1/128T|1/256T|1D|1/2D|1/4D|1/8D|1/16D|1/32D|1/64D|1/128D|1/256D";
constexpr char kWaves[] = "Sine|Triangle|Saw|Ramp|Square|Pulse";

constexpr ModuleValue kLfo[] = {
    { "Waveform", "Sine|Triangle|Saw|Pulse|Ramp|Log|S & H 1|S & H 2", 0, 0, "Sine" }, { "Sync Mode", kSync, 0, 0, "Note" }, { "Note", kNotes, 0, 0, "1/2" }, { "Frequency", "Hz", 0, 30, "1 Hz" }, { "Phase", "deg", 0, 360, "0 deg" },
    { "Random Phase", kSwitch, 0, 0, "Off" }, { "Shape", "%", 0, 100, "0 %" }, { "Retrigger Mode", kRetrigger, 0, 0, "Sync to Project Start" }, { "Hold Modulator Output", kSwitch, 0, 0, "Off" },
};
constexpr ModuleValue kCurve[] = {
    { "Mode", "Loop|One-Shot", 0, 0, "Loop" }, { "Sync Mode", kSync, 0, 0, "Note" }, { "Note", kNotes, 0, 0, "1/2" }, { "Frequency", "Hz", 0, 30, "1 Hz" }, { "Phase", "deg", 0, 360, "0 deg" },
    { "Random Phase", kSwitch, 0, 0, "Off" }, { "Retrigger Mode", kRetrigger, 0, 0, "Sync to Project Start" }, { "Hold Modulator Output", kSwitch, 0, 0, "Off" },
};
constexpr ModuleValue kFollower[] = { { "Attack", "%", 0, 100, "0 %" }, { "Release", "%", 0, 100, "25 %" }, { "Threshold", "%", 0, 100, "0 %" }, { "Gain", "%", -100, 100, "0 %" } };
constexpr ModuleValue kAttackDecay[] = {
    { "Note", kNotesTo64, 0, 0, "1/4" }, { "Curve Shape", "", 0, 100, "50" }, { "Skew", "%", 0, 100, "0 %" }, { "Retrigger Mode", kRetriggerNoMidi, 0, 0, "Sync to Project Start" }, { "Hold Modulator Output", kSwitch, 0, 0, "Off" },
};
constexpr ModuleValue kSteps[] = {
    { "Number of Steps", "", 2, 32, "16 Steps" }, { "Sync Mode", kSync, 0, 0, "Note" }, { "Note", kNotesOfSteps, 0, 0, "1/16" }, { "Frequency", "Hz", 0.01, 30, "1 Hz" }, { "Retrigger Mode", kRetrigger, 0, 0, "Sync to Project Start" },
    { "Slope", "No Slope|Slope on Rising Edges|Slope on Falling Edges|Slope on All Edges", 0, 0, "No Slope" }, { "Slope Amount", "%", 0, 100, "100 %" }, { "Hold Modulator Output", kSwitch, 0, 0, "Off" },
    { "Step 1", "", -1, 1, "0" }, { "Step 2", "", -1, 1, "0" }, { "Step 3", "", -1, 1, "0" }, { "Step 4", "", -1, 1, "0" }, { "Step 5", "", -1, 1, "0" }, { "Step 6", "", -1, 1, "0" }, { "Step 7", "", -1, 1, "0" }, { "Step 8", "", -1, 1, "0" },
    { "Step 9", "", -1, 1, "0" }, { "Step 10", "", -1, 1, "0" }, { "Step 11", "", -1, 1, "0" }, { "Step 12", "", -1, 1, "0" }, { "Step 13", "", -1, 1, "0" }, { "Step 14", "", -1, 1, "0" }, { "Step 15", "", -1, 1, "0" }, { "Step 16", "", -1, 1, "0" },
    { "Step 17", "", -1, 1, "0" }, { "Step 18", "", -1, 1, "0" }, { "Step 19", "", -1, 1, "0" }, { "Step 20", "", -1, 1, "0" }, { "Step 21", "", -1, 1, "0" }, { "Step 22", "", -1, 1, "0" }, { "Step 23", "", -1, 1, "0" }, { "Step 24", "", -1, 1, "0" },
    { "Step 25", "", -1, 1, "0" }, { "Step 26", "", -1, 1, "0" }, { "Step 27", "", -1, 1, "0" }, { "Step 28", "", -1, 1, "0" }, { "Step 29", "", -1, 1, "0" }, { "Step 30", "", -1, 1, "0" }, { "Step 31", "", -1, 1, "0" }, { "Step 32", "", -1, 1, "0" },
};
constexpr ModuleValue kKnob[] = { { "Macro Knob", "%", -100, 100, "0 %" } };
constexpr ModuleValue kWavefold[] = {
    { "Note", kNotesTo64, 0, 0, "1/4" }, { "Shape", "%", 0, 100, "0 %" }, { "Fold", "", 0, 6, "1" }, { "Phase", "deg", 0, 360, "0 deg" }, { "Retrigger Mode", kRetriggerNoMidi, 0, 0, "Sync to Project Start" }, { "Hold Modulator Output", kSwitch, 0, 0, "Off" },
};
constexpr ModuleValue kRandom[] = {
    { "Model", "Perlin|Random Bezier|Random Lines|Lorenz \xCE\xA3|Lorenz \xCE\xA1|Lorenz \xCE\x92|R\xC3\xB6ssler X|R\xC3\xB6ssler Y|R\xC3\xB6ssler Z", 0, 0, "Perlin" }, { "Speed", "%", 0, 100, "10 %" }, { "Hold Modulator Output", kSwitch, 0, 0, "Off" },
};
constexpr ModuleValue kSampleHold[] = {
    { "Modulator Input", "%", 0, 100, "0 %" }, { "Sync Mode", kSwitch, 0, 0, "Off" }, { "Note", kNotesTo64, 0, 0, "1/4" }, { "Frequency", "Hz", 0, 30, "8 Hz" }, { "Retrigger Mode", kRetriggerNoMidi, 0, 0, "Sync to Project Start" }, { "Hold Modulator Output", kSwitch, 0, 0, "Off" },
};
constexpr ModuleValue kMorph[] = {
    { "Waveform (LFO 1)", kWaves, 0, 0, "Sine" }, { "Note (LFO 1)", kNotesTo64, 0, 0, "1/4" }, { "Phase (LFO 1)", "deg", 0, 360, "0 deg" }, { "Waveform (LFO 2)", kWaves, 0, 0, "Square" }, { "Note (LFO 2)", kNotesTo64, 0, 0, "1/4" },
    { "Phase (LFO 2)", "deg", 0, 360, "0 deg" }, { "Morph", "%", -100, 100, "0 %" }, { "Sync Note", kSwitch, 0, 0, "On" }, { "Retrigger Mode", kRetriggerNoMidi, 0, 0, "Sync to Project Start" }, { "Hold Modulator Output", kSwitch, 0, 0, "Off" },
};
constexpr ModuleValue kCrossfader[] = { { "Modulator Input 1", "%", 0, 100, "0 %" }, { "Modulator Input 2", "%", 0, 100, "100 %" }, { "Crossfade", "%", 0, 100, "0 %" }, { "Hold Modulator Output", kSwitch, 0, 0, "Off" } };
constexpr ModuleValue kScripter[] = { { "Modulator Input", "", 0, 100, "0" }, { "Hold Modulator Output", kSwitch, 0, 0, "Off" } };

constexpr char kPlace[] = "modulator";
const StripModule kModulators[] = {
    { kPlace, "LFO", kLfo }, { kPlace, "Shaper", kCurve }, { kPlace, "Envelope Follower", kFollower }, { kPlace, "Step Modulator", kSteps }, { kPlace, "Macro Knob", kKnob }, { kPlace, "Attack Decay", kAttackDecay },
    { kPlace, "Morph LFO", kMorph }, { kPlace, "Wavefold LFO", kWavefold }, { kPlace, "Random", kRandom }, { kPlace, "Sample & Hold", kSampleHold }, { kPlace, "Crossfader", kCrossfader }, { kPlace, "ModScripter", kScripter },
};

} // namespace

std::span<const StripModule> modulatorList() { return kModulators; }

const StripModule* modulatorCalled(const std::string& name)
{
    const auto m = std::find_if(std::begin(kModulators), std::end(kModulators), [&](const StripModule& x) { return alikeNames(x.name, name); });
    return m == std::end(kModulators) ? nullptr : m;
}

const char* onlyInWindow(const std::string& name) { return name == "Shaper" ? "curve" : name == "ModScripter" ? "script" : nullptr; }

} // namespace cunductor::requests
