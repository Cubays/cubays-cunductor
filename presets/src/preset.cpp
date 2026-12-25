// The calls from outside: tells the formats apart and hands on to them.
#include "cunductor/preset.h"

#include <algorithm>

#include "content.h"
#include "file_bytes.h"
#include "serum1.h"
#include "serum2.h"
#include "text.h"
#include "vital.h"
#include "vst3_preset.h"

namespace cunductor::presets {
namespace {

std::optional<Preset> parseVst3(Bytes file, const std::string& stem, Why* why)
{
    std::string error;
    auto parts = findVst3Preset(file, &error);
    if (!parts) return refuse(why, Refusal::Broken, error);
    if (const char* none = noStateIn(*parts)) return refuse(why, Refusal::NoState, none);

    std::optional<Preset> out;
    if (lower(parts->classId) == lower(vital::kClassId)) {
        out = vital::parseState(*parts->component, stem, why);
        if (!out) return out;
    } else if (serum1::isClassId(parts->classId)) {
        out = serum1::parseState(*parts->component, stem, why);
        if (!out) return out;
    } else {
        out.emplace();
        out->plugin = lower(parts->classId) == lower(serum2::kClassId) ? "Serum 2" : infoValue(parts->info, "PlugInName");
        out->name = stem;
        out->style = infoValue(parts->info, "MusicalCategory");
        PlainState state{ { parts->component->begin(), parts->component->end() }, {} };
        if (parts->controller) state.controller.assign(parts->controller->begin(), parts->controller->end());
        out->content = std::make_shared<Content>(Content{ std::move(state) });
    }
    out->format = Format::VstPreset;
    out->classId = parts->classId;
    return out;
}

Comparison comparePlain(const State& meant, const State& readBack)
{
    Comparison out;
    const auto& a = meant.component;
    const auto& b = readBack.component;
    out.nameTaken = meant.presetName == readBack.presetName;
    out.compared = std::max(a.size(), b.size());
    out.different = out.compared - std::min(a.size(), b.size());
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) out.different += a[i] != b[i];
    out.match = out.different ? Match::CannotTell : Match::Same;
    out.text = out.different ? "the state of this plug-in cannot be decoded, and " + std::to_string(out.different) + " of " + std::to_string(out.compared)
                                   + " bytes differ from the preset; many plug-ins write some bytes anew each time"
                             : "the plug-in holds the state of the preset";
    return out;
}

} // namespace

const char* refusalName(Refusal refusal)
{
    switch (refusal) {
    case Refusal::None: return "none";
    case Refusal::Unreadable: return "unreadable";
    case Refusal::TooBig: return "too-big";
    case Refusal::UnknownFormat: return "unknown-format";
    case Refusal::Broken: return "broken";
    case Refusal::WrongPlugin: return "wrong-plugin";
    case Refusal::NewerVersion: return "newer-version";
    case Refusal::NotYet: return "not-yet";
    case Refusal::NoState: return "no-state";
    case Refusal::PluginState: return "plugin-state";
    }
    return "?";
}

std::optional<Preset> readPreset(const std::wstring& path, Why* why)
{
    std::vector<uint8_t> file;
    switch (readWhole(path, kMaxFile, file)) {
    case FileRead::Failed: return refuse(why, Refusal::Unreadable, "it cannot be opened: it is gone, locked or not a file");
    case FileRead::TooBig: return refuse(why, Refusal::TooBig, "it is bigger than any preset (over 64 MB)");
    case FileRead::Ok: break;
    }
    return parsePreset(file, path, why);
}

std::optional<Preset> parsePreset(std::span<const uint8_t> file, std::wstring_view path, Why* why)
{
    if (why) *why = {};
    const std::string stem = fileStem(path);
    if (file.empty()) return refuse(why, Refusal::Broken, "it is empty");
    if (file.size() > kMaxFile) return refuse(why, Refusal::TooBig, "it is bigger than any preset (over 64 MB)");
    if (startsWith(file, "VST3")) return parseVst3(file, stem, why);
    if (startsWith(file, "CcnK")) return serum1::parse(file, stem, why);
    if (serum2::isFile(file)) return refuse(why, Refusal::NotYet, "presets of Serum 2 cannot be loaded yet");
    std::string_view text = asText(file);
    size_t first = text.find_first_not_of(" \t\r\n");
    if (startsWith(file, "\xEF\xBB\xBF{") || (first != text.npos && text[first] == '{') || lower(narrow(path)).ends_with(".vital"))
        return vital::parse(file, stem, why);
    return refuse(why, Refusal::UnknownFormat, "it is no preset of a plug-in that is supported");
}

bool belongsTo(const Preset& preset, std::string_view classId)
{
    if (!preset.content) return false;
    if (std::holds_alternative<VitalSound>(preset.content->sound)) return lower(classId) == lower(vital::kClassId);
    if (std::holds_alternative<SerumSound>(preset.content->sound)) return serum1::isClassId(classId);
    return !classId.empty() && lower(classId) == lower(preset.classId);
}

std::optional<State> buildState(const Preset& preset, const State& current, Why* why)
{
    if (why) *why = {};
    if (!preset.content) return refuse(why, Refusal::Unreadable, "it was not read");
    if (!belongsTo(preset, current.classId))
        return refuse(why, Refusal::WrongPlugin, "it belongs to " + (preset.plugin.empty() ? std::string("another plug-in") : preset.plugin) + ", not to the plug-in it is meant for");
    const auto& sound = preset.content->sound;
    if (auto* s = std::get_if<VitalSound>(&sound)) return vital::build(*s, current, why);
    if (auto* s = std::get_if<SerumSound>(&sound)) return serum1::build(*s, current, preset.name, why);
    const auto& plain = std::get<PlainState>(sound);
    return State{ current.classId, preset.name, plain.component, plain.controller };
}

Comparison compareStates(const State& meant, const State& readBack)
{
    if (lower(meant.classId) != lower(readBack.classId)) {
        Comparison out;
        out.match = Match::Other;
        out.text = "another plug-in is in this place now";
        return out;
    }
    if (lower(meant.classId) == lower(vital::kClassId)) return vital::compare(meant, readBack);
    if (serum1::isClassId(meant.classId)) return serum1::compare(meant, readBack);
    return comparePlain(meant, readBack);
}

} // namespace cunductor::presets
