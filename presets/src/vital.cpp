#include "vital.h"

#include <algorithm>
#include <cstdlib>

#include "bounded_json.h"
#include "json_match.h"
#include "text.h"
#include "vital_rules.h"
#include "vst2_bank.h"

namespace cunductor::presets::vital {
namespace {

constexpr uint32_t kPluginId = fourCc("Vita");

struct Held {               // what a state of Vital holds
    Bank bank;
    size_t jsonSize = 0;    // the rest of the chunk belongs to the plug-in's framework and stays
    Json document;
};

std::optional<Held> open(Bytes component)
{
    if (component.size() > kMaxState) return std::nullopt;
    auto bank = findBank(component);
    if (!bank || bank->pluginId != kPluginId) return std::nullopt;
    std::string_view text = asText(bank->chunk);
    text = text.substr(0, text.find('\0'));
    auto document = parseBounded(text, nullptr);
    if (!document || !(*document)["settings"].isObject()) return std::nullopt;
    return Held{ *bank, text.size(), std::move(*document) };
}

std::optional<Preset> fromDocument(Json document, const std::string& stem, Why* why)
{
    if (auto fault = findFault(document)) return refuse(why, Refusal::Broken, *fault);
    // Without a name Vital keeps the one of the sound before.
    if (document["preset_name"].str().empty()) document.set("preset_name", stem.empty() ? "Unnamed" : stem);
    Preset out;
    out.format = Format::Vital;
    out.plugin = "Vital";
    out.name = shown(document["preset_name"].str());
    out.author = shown(document["author"].str());
    out.style = shown(document["preset_style"].str());
    out.version = shown(document["synth_version"].str(), 40);
    out.content = std::make_shared<Content>(Content{ VitalSound{ std::move(document) } });
    return out;
}

// As many modulations as Vital has, so that what it writes back can be compared one by one.
Json withAllModulations(const Json& document, size_t count)
{
    Json modulations = document["settings"]["modulations"];
    while (modulations.items().size() < count) modulations.push(Json::object().set("destination", "").set("source", ""));
    Json settings = document["settings"];
    settings.set("modulations", std::move(modulations));
    Json out = document;
    out.set("settings", std::move(settings));
    return out;
}

int sextet(char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    return c == '+' ? 62 : 63;
}

// 16-bit sound in base64.
std::vector<int16_t> soundOf(const std::string& text)
{
    std::vector<int16_t> out;
    out.reserve(text.size() / 8 * 3 + 2);
    uint32_t bits = 0, count = 0;
    uint8_t low = 0;
    bool second = false;
    for (char c : text) {
        if (c == '=') break;
        bits = bits << 6 | (uint32_t)sextet(c);
        if ((count += 6) < 8) continue;
        count -= 8;
        uint8_t byte = (uint8_t)(bits >> count);
        if (second) out.push_back((int16_t)(byte << 8 | low));
        low = byte;
        second = !second;
    }
    return out;
}

// The same after rounding, and `later` samples later.
bool nearSound(const std::vector<int16_t>& a, const std::vector<int16_t>& b, size_t later)
{
    if (a.size() != b.size() || a.size() < later) return false;
    return std::all_of(b.begin(), b.begin() + later, [](int16_t v) { return v == 0; })
        && std::equal(a.begin(), a.end() - later, b.begin() + later, [](int x, int y) { return std::abs(x - y) <= 1; });
}

// What Vital 1.5.5 writes back differently whatever it is given: the host's tempo, its own version in every
// wavetable, its noise, which it makes anew at each load, and sound it has rounded once more. A sample starts 4 samples later
// each time, with silence before it.
bool byItself(const std::string& name, const Json& meant, const Json& found, bool noise)
{
    if (name == "beats_per_minute") return true;
    if (name.starts_with("wavetables[") && name.ends_with("].version")) return true;
    const bool sample = name == "sample.samples" || name == "sample.samples_stereo";
    if (sample && noise) return meant.str().size() == found.str().size();
    if (!sample && !name.ends_with(".audio_file")) return false;
    const auto a = soundOf(meant.str()), b = soundOf(found.str());
    return nearSound(a, b, 0) || (sample && nearSound(a, b, 4));
}

} // namespace

std::optional<Preset> parse(Bytes file, const std::string& stem, Why* why)
{
    std::string_view text = asText(file);
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    std::string error;
    auto document = parseBounded(text, &error);
    if (!document) return refuse(why, Refusal::Broken, "its content is damaged or cut off (" + error + ")");
    return fromDocument(std::move(*document), stem, why);
}

std::optional<Preset> parseState(Bytes component, const std::string& stem, Why* why)
{
    auto held = open(component);
    if (!held) return refuse(why, Refusal::Broken, "the state of Vital in it is damaged");
    return fromDocument(std::move(held->document), stem, why);
}

std::optional<State> build(const VitalSound& sound, const State& current, Why* why)
{
    auto held = open(current.component);
    if (!held || findFault(held->document)) return refuse(why, Refusal::PluginState, "its present state is not what Vital is known to give");
    const std::string& saved = sound.document["synth_version"].str();
    const std::string& running = held->document["synth_version"].str();
    if (isNewer(saved, running))
        return refuse(why, Refusal::NewerVersion, "it was saved by Vital " + shown(saved, 40) + " and the one in the project is " + shown(running, 40));
    if (auto fault = findMismatch(sound.document, held->document)) return refuse(why, Refusal::Broken, *fault);

    size_t slots = held->document["settings"]["modulations"].items().size();
    bool full = sound.document["settings"]["modulations"].items().size() == slots;
    // Written from what the strict parser understood, so that Vital reads the same.
    std::string text = full ? sound.document.dump() : withAllModulations(sound.document, slots).dump();
    Bytes rest = held->bank.chunk.subspan(held->jsonSize);
    std::vector<uint8_t> chunk(text.begin(), text.end());
    chunk.insert(chunk.end(), rest.begin(), rest.end());
    if (rest.empty()) chunk.push_back(0);
    if (chunk.size() + current.component.size() > kMaxState) return refuse(why, Refusal::TooBig, "it is too big");

    State out;
    out.classId = current.classId;
    out.presetName = shown(sound.document["preset_name"].str());
    out.component = withChunk(current.component, held->bank, chunk);
    out.controller = current.controller;
    return out;
}

Comparison compare(const State& meant, const State& readBack)
{
    Comparison out;
    auto wanted = open(meant.component), found = open(readBack.component);
    if (!wanted || !found) {
        out.match = found ? Match::CannotTell : Match::Other;
        out.text = found ? "the state that was meant is not one of Vital" : "what Vital gives back cannot be read";
        return out;
    }
    const std::string& name = wanted->document["preset_name"].str();
    const std::string& now = found->document["preset_name"].str();
    out.nameTaken = name == now;
    JsonMatch match;
    const bool noise = wanted->document["settings"]["sample"]["name"].str() == "White Noise";
    matchJson(wanted->document["settings"], found->document["settings"], "", match,
              [noise](const std::string& what, const Json& meantValue, const Json& foundValue) { return byItself(what, meantValue, foundValue, noise); });
    out.compared = match.compared;
    out.different = match.different;
    out.differences = std::move(match.differences);
    out.match = !out.nameTaken ? Match::Other : out.different ? Match::Partly : Match::Same;
    if (out.match == Match::Same) {
        out.text = "Vital holds the preset";
    } else if (out.match == Match::Other) {
        out.text = "Vital did not take the preset: it shows \"" + shown(now) + "\"";
    } else {
        out.text = "Vital took the preset, but " + std::to_string(out.different) + " of " + std::to_string(out.compared) + " settings differ";
        if (isNewer(found->document["synth_version"].str(), wanted->document["synth_version"].str()))
            out.text += "; it comes from Vital " + shown(wanted->document["synth_version"].str(), 40) + ", which this version converts";
    }
    return out;
}

} // namespace cunductor::presets::vital
