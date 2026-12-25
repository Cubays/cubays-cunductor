// One preset file: whether it can be used, the state its plug-in takes, and whether the plug-in took it.
// Any thread, no Cubase. Files are read, never written.
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace cunductor::presets {

enum class Format { Vital, VstPreset, Serum1, Serum2 };

enum class Refusal {
    None,
    Unreadable,     // it is gone, locked or no file
    TooBig,
    UnknownFormat,  // no preset, or of a plug-in whose files are not known here
    Broken,         // damaged, cut off, or something in it would harm the plug-in
    WrongPlugin,    // of another plug-in than the one it is meant for
    NewerVersion,   // saved by a newer version than the plug-in that is running, which would ignore it
    NotYet,         // a known format that is not supported yet
    NoState,        // holds something else than a plug-in state; only Cubase itself can load it
    PluginState,    // the file is fine, but the plug-in's present state is not in the expected form
};
const char* refusalName(Refusal refusal);   // short, for counts

struct Why {
    Refusal refusal = Refusal::None;
    std::string text;               // a sentence for people: "this file cannot be used, because ..."
};

// What the core reads from a plug-in and writes back (CuPluginStateView): copy the fields over, keep its instanceToken.
struct State {
    std::string classId;            // 32 characters, as Cubase and .vstpreset files write it
    std::string presetName;         // the name Cubase shows
    std::vector<uint8_t> component, controller;
};

struct Content;                     // the checked content of a file, private to the piece

struct Preset {
    Format format = Format::Vital;
    std::string plugin;             // "Vital", "Serum", "Serum 2"; of another .vstpreset the name in the file, or ""
    std::string classId;            // only from a .vstpreset
    std::string name, author, style;
    std::string version;            // of the plug-in that saved it; "" = the file does not say
    std::shared_ptr<const Content> content;
};

// Reads and checks a whole file. `path` gives the name when the file holds none. `why` may be NULL.
std::optional<Preset> readPreset(const std::wstring& path, Why* why);
std::optional<Preset> parsePreset(std::span<const uint8_t> file, std::wstring_view path, Why* why);

// Whether a preset is for the plug-in with this class id.
bool belongsTo(const Preset& preset, std::string_view classId);

// The state to write: `current` as just read from the running plug-in, with the preset in it.
// Before writing it: a parameter with a curve goes back to that curve with Read on, and with Write on while Cubase plays every value
// the preset changes becomes a curve of its own, which then holds the next preset too (CuPluginAutomation, CU_CHAIN_SLOT_AUTOMATED).
std::optional<State> buildState(const Preset& preset, const State& current, Why* why);

enum class Match {
    Same,           // the plug-in holds the preset
    Partly,         // it has the preset's name, but some of its content differs
    Other,          // it holds something else
    CannotTell,     // the state of this plug-in cannot be decoded here, and its bytes differ
};

struct Comparison {
    Match match = Match::CannotTell;
    bool nameTaken = false;
    size_t compared = 0, different = 0;     // settings (Vital), values (Serum), bytes (other plug-ins)
    std::vector<std::string> differences;   // the first few, for people
    std::string text;                       // one sentence
};

// Compares decoded content and name, not bytes. CU_PSTATE_OK is no proof that a plug-in took a state; this is.
Comparison compareStates(const State& meant, const State& readBack);

} // namespace cunductor::presets
