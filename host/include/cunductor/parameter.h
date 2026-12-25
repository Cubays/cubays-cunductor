// One parameter of one plug-in: its state now, and writing it. UI thread.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cunductor::host {

enum class Seat { Unknown, Insert, Instrument, Rack, Modulator, Strip, Eq, Pre };       // the last three: see strip.h

// Where a parameter was found. The numbers are the core's: `plugin` is good while the project is open, the others for one visit.
struct ParameterPlace {
    uint64_t track = 0;             // 0 = a rack instrument without a track
    uint64_t plugin = 0;
    uint32_t param = 0;             // VST3 ParamID
    int index = 0;                  // in the plug-in's list
    int generation = -1;
    std::string trackName, pluginName, paramName;
    Seat seat = Seat::Unknown;      // where the plug-in sits
    int number = 0;                 // from 1: the insert or modulator slot, or its place among the rack instruments; 0 = an instrument
    int steps = 0;
    std::string unit;
    bool readOnly = false;
    bool hidden = false, bypass = false;            // ... it is the switch that takes the plug-in out of the sound
};

enum class Found { Yes, UnknownId, OldId, Gone, NoParam };
// Resolves a plug-in id of cunductor_context / cunductor_project and a VST3 ParamID.
Found findParameter(std::string_view pluginId, uint32_t param, ParameterPlace& out);
Found findPlugin(std::string_view pluginId, ParameterPlace& out);        // the same without a parameter
// Every parameter of a plug-in by its number, in the plug-in's order. Empty = it is gone.
std::vector<ParameterPlace> parametersOf(uint64_t plugin);
// By Cubase's own name, of the EQ and the Pre section only: "band1:freq", "lowCutOn".
std::optional<uint32_t> parameterCalled(uint64_t plugin, const char* name);
// After the project was away. false = it is not certain that this is the same parameter.
bool findAgain(ParameterPlace& p);

// It has not moved to another slot since. An insert of a track that is not selected is looked up with the track watched.
bool inItsSeat(const ParameterPlace& p);

struct ParameterState {
    bool there = false;             // the plug-in is alive and on the track it was on
    int generation = -1;            // -1 also when another parameter is in its place now
    std::optional<double> value;    // normalised, as the plug-in has it; where a modulator moves it, what he has set
    std::optional<double> held;     // as Cubase holds it: automation wins here first
    std::string text;
    std::optional<bool> modulated;  // a modulator moves it, and nobody can tell what he has set; empty = cannot be told: do not write
    std::optional<bool> automationRead, automationWrite;     // empty = cannot be told: do not write
};
ParameterState readParameter(const ParameterPlace& p);
std::string parameterText(const ParameterPlace& p, double normalized);

// The value for a text as the plug-in shows it ("-6 dB", "Saw"). None: `choices` has values and texts to choose from.
struct TextValue {
    std::optional<double> value;
    std::vector<std::pair<double, std::string>> choices;
};
TextValue valueForText(const ParameterPlace& p, const std::string& text);

// One gesture, all three in the same UI turn, the end always. false = the plug-in or Cubase failed in the call and nothing is
// known about what it left. true proves nothing either: read the parameter back.
bool beginEdit(const ParameterPlace& p);
bool performEdit(const ParameterPlace& p, double normalized);
bool endEdit(const ParameterPlace& p);
// Keeps Cubase from folding the next edit into the one before in the MixConsole History. Without effect while an edit of the last
// 0.3 s is pending.
void resetMergeWindow();

bool showEditor(const ParameterPlace& p);     // the plug-in's window; false = Cubays can open it for inserts only

uint64_t selectedTrack();           // the active track, 0 = none

} // namespace cunductor::host
