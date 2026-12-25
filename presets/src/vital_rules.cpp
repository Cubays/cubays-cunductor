#include "vital_rules.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <initializer_list>
#include <string_view>

namespace cunductor::presets::vital {
namespace {

using Names = std::initializer_list<const char*>;
using Fault = std::optional<std::string>;

constexpr int64_t kFrameBytes = 2048 * 4;       // one cycle, single precision
constexpr int64_t kLastFrame = 256;
constexpr int64_t kMaxLinePoints = 100;         // Vital's buffer in its public source ...
constexpr int64_t kMaxLinePoints15 = 130;       // ... and the most seen in a preset saved by 1.5.5
constexpr size_t kMaxGroups = 16, kMaxComponents = 64, kMaxKeyframes = 257;

// The parts of a wavetable with the members Vital reads from each.
struct Component {
    const char* type;
    Names numbers, flags;
    Names frameNumbers;
};
const Component kComponents[] = {
    { "Wave Source", { "interpolation", "interpolation_style" }, {}, {} },
    { "Shepard Tone Source", { "interpolation", "interpolation_style" }, {}, {} },
    { "Line Source", { "interpolation_style", "num_points" }, {}, { "pull_power" } },
    { "Audio File Source", { "interpolation_style", "audio_sample_rate", "fade_style", "phase_style", "random_seed", "window_size" },
      { "normalize_gain" }, { "start_position", "window_fade", "window_size" } },
    { "Phase Shift", { "interpolation_style", "style" }, {}, { "mix", "phase" } },
    { "Wave Window", { "interpolation_style", "window_shape" }, {}, { "left_position", "right_position" } },
    { "Frequency Filter", { "interpolation_style", "style" }, { "normalize" }, { "cutoff", "shape" } },
    { "Slew Limiter", { "interpolation_style" }, {}, { "down_run_rise", "up_run_rise" } },
    { "Wave Folder", { "interpolation_style" }, {}, { "fold_boost" } },
    { "Wave Warp", { "interpolation_style" }, { "horizontal_asymmetric", "vertical_asymmetric" }, { "horizontal_power", "vertical_power" } },
};

std::array<int64_t, 2> version(std::string_view text)   // "1.5.5" -> 1, 5; -1 = no version
{
    std::array<int64_t, 2> out{ -1, -1 };
    for (int64_t& part : out) {
        auto r = std::from_chars(text.data(), text.data() + text.size(), part);
        if (r.ec != std::errc() || part < 0) return { -1, -1 };
        text.remove_prefix((size_t)(r.ptr - text.data()));
        if (!text.empty() && text[0] == '.') text.remove_prefix(1);
    }
    return out;
}

// Bytes in a base64 text, -1 = it is none.
int64_t decodedSize(const std::string& text)
{
    size_t end = text.size();
    if (end % 4) return -1;
    for (int pad = 0; pad < 2 && end && text[end - 1] == '='; ++pad) --end;
    for (size_t i = 0; i < end; ++i) {
        char c = text[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '/')) return -1;
    }
    return (int64_t)(end * 3 / 4);
}

const char* missing(const Json& part, Names names, bool (Json::*is)() const)
{
    for (const char* name : names)
        if (!(part[name].*is)()) return name;
    return nullptr;
}

Fault damaged(const std::string& what) { return what + " is missing or damaged"; }

bool holdsNumbers(const Json& list, int64_t count)
{
    return list.isArray() && (int64_t)list.items().size() >= count
        && std::all_of(list.items().begin(), list.items().end(), [](const Json& v) { return v.isNumber(); });
}

Fault lineFault(const Json& line, bool named, int64_t maxPoints, const std::string& what)
{
    int64_t points = line["num_points"].intOr(0);
    if (points > maxPoints) return what + " has more points than Vital can hold";
    if (points < 1 || !holdsNumbers(line["points"], points * 2) || !holdsNumbers(line["powers"], points)) return damaged(what);
    if (named && (!line["name"].isString() || !line["smooth"].isBool())) return damaged(what);
    return std::nullopt;
}

Fault keyframeFault(const Json& frame, const Component& rule, int64_t maxPoints)
{
    const std::string what = std::string("a frame of a wavetable (") + rule.type + ")";
    int64_t position = frame["position"].intOr(-1);
    if (position < 0 || position > kLastFrame || missing(frame, rule.frameNumbers, &Json::isNumber)) return damaged(what);
    std::string_view type = rule.type;
    if (type == "Wave Source" || type == "Shepard Tone Source") {
        if (!frame["wave_data"].isString() || decodedSize(frame["wave_data"].str()) != kFrameBytes) return damaged(what);
    } else if (type == "Line Source") {
        bool own = frame.has("line");           // older presets keep the points in the frame itself
        return lineFault(own ? frame["line"] : frame, own, maxPoints, "a line of a wavetable");
    }
    return std::nullopt;
}

// Vital writes an empty list as null.
bool isList(const Json& part, size_t max) { return part.isNull() || (part.isArray() && part.items().size() <= max); }

Fault wavetableFault(const Json& table, int64_t maxPoints)
{
    const std::string what = "a wavetable";
    if (!table["name"].isString() || (table.has("author") && !table["author"].isString()) || !table["version"].isString()
        || missing(table, { "full_normalize", "remove_all_dc" }, &Json::isBool) || !table.has("groups") || !isList(table["groups"], kMaxGroups))
        return damaged(what);
    for (const Json& group : table["groups"].items()) {
        if (!group.has("components") || !isList(group["components"], kMaxComponents)) return damaged(what);
        for (const Json& part : group["components"].items()) {
            auto rule = std::find_if(std::begin(kComponents), std::end(kComponents), [&](const Component& c) { return part["type"].str() == c.type; });
            if (rule == std::end(kComponents)) return "a wavetable has a part of an unknown kind";
            if (missing(part, rule->numbers, &Json::isNumber) || missing(part, rule->flags, &Json::isBool)
                || !part.has("keyframes") || !isList(part["keyframes"], kMaxKeyframes))
                return damaged(what);
            if (std::string_view(rule->type) == "Audio File Source" && (!part["audio_file"].isString() || decodedSize(part["audio_file"].str()) < 0))
                return damaged("the sound of a wavetable");
            for (const Json& frame : part["keyframes"].items())
                if (Fault f = keyframeFault(frame, *rule, maxPoints)) return f;
        }
    }
    return std::nullopt;
}

Fault sampleFault(const Json& sample)
{
    int64_t length = sample["length"].intOr(-1);
    bool good = sample["name"].isString() && sample["sample_rate"].isNumber() && length >= 0 && length <= INT32_MAX;
    for (const char* side : { "samples", "samples_stereo" }) {
        if (!sample.has(side) && std::string_view(side) == "samples_stereo") continue;
        good = good && sample[side].isString() && decodedSize(sample[side].str()) >= length * 2;
    }
    return good ? std::nullopt : damaged("its sample");
}

Fault modulationFault(const Json& modulation, int64_t maxPoints)
{
    if (missing(modulation, { "source", "destination" }, &Json::isString)) return damaged("a modulation");
    return modulation.has("line_mapping") ? lineFault(modulation["line_mapping"], true, maxPoints, "the curve of a modulation") : std::nullopt;
}

} // namespace

bool isNewer(const std::string& a, const std::string& than)
{
    return version(a) > version(than);
}

std::optional<std::string> findFault(const Json& preset)
{
    if (!preset.isObject()) return "it holds no preset";
    if (!preset["settings"].isObject()) return "it holds no settings";
    if (!preset["synth_version"].isString() || version(preset["synth_version"].str())[0] < 0) return "it does not say which version of Vital saved it";
    for (const char* text : { "preset_name", "author", "comments", "preset_style", "macro1", "macro2", "macro3", "macro4" })
        if (preset.has(text) && !preset[text].isString()) return damaged(std::string("its \"") + text + "\"");
    if (preset.has("tuning") && !preset["tuning"].isObject()) return damaged("its tuning");

    const Json& settings = preset["settings"];
    for (const char* list : { "lfos", "modulations", "wavetables" })
        if (!settings[list].isArray()) return damaged(std::string("its list \"") + list + "\"");
    const int64_t maxPoints = isNewer("1.5", preset["synth_version"].str()) ? kMaxLinePoints : kMaxLinePoints15;
    for (const Json& lfo : settings["lfos"].items())
        if (Fault f = lineFault(lfo, true, maxPoints, "an LFO")) return f;
    for (const Json& modulation : settings["modulations"].items())
        if (Fault f = modulationFault(modulation, maxPoints)) return f;
    for (const Json& table : settings["wavetables"].items())
        if (Fault f = wavetableFault(table, maxPoints)) return f;
    return sampleFault(settings["sample"]);
}

std::optional<std::string> findMismatch(const Json& preset, const Json& current)
{
    const Json& settings = preset["settings"];
    const Json& own = current["settings"];
    for (const auto& [name, value] : settings.members()) {
        if (!own.has(name)) continue;           // Vital looks only for the settings it knows
        const Json& mine = own[name];
        if (value.isNumber() ? !mine.isNumber() : value.type() != mine.type()) return "its setting \"" + name.substr(0, 60) + "\" is of the wrong kind";
    }
    for (const char* list : { "lfos", "wavetables" })
        if (settings[list].items().size() != own[list].items().size()) return std::string("it does not have as many ") + list + " as Vital";
    if (settings["modulations"].items().size() > own["modulations"].items().size()) return "it has more modulations than Vital";
    for (const Json& modulation : settings["modulations"].items())
        if (!modulation["destination"].str().empty() && !own.has(modulation["destination"].str())) return "a modulation goes to a setting Vital does not have";
    return std::nullopt;
}

} // namespace cunductor::presets::vital
