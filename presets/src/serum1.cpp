#include "serum1.h"

#include <algorithm>
#include <bit>
#include <cmath>

#include "inflate.h"
#include "text.h"
#include "vst2_bank.h"

namespace cunductor::presets::serum1 {
namespace {

constexpr uint32_t kPluginId = fourCc("XfsX");

// The first stream has had seven lengths over the years (20,704 to 172,736 bytes), all with these fields in the same place.
constexpr size_t kName = 18802, kNameSize = 46;
constexpr size_t kAuthor = 18848, kAuthorSize = 48;
constexpr size_t kFieldsEnd = 19168;                // after the names of the macros
constexpr uint64_t kMaxSettings = 1u << 20;
constexpr uint64_t kMaxSounds = 256u << 20;         // tables and noise; 49 MB seen
constexpr size_t kMaxCompared = 64u << 20;          // of them, number by number

struct Unfolded {
    std::vector<uint8_t> settings;
    Stream sounds;                                  // its bytes only when asked for
};

std::optional<Unfolded> unfold(Bytes chunk, const char** error, size_t keepSounds = 0)
{
    auto fail = [&](const char* why) { *error = why; return std::nullopt; };
    if (chunk.size() < 12) return fail("it is cut off");
    Bytes streams = chunk.first(chunk.size() - 4);
    size_t first = le32(chunk, streams.size());
    if (first < 8 || first > streams.size() || streams.size() - first < 8) return fail("it is damaged or cut off");
    Stream settings, sounds;
    Unpacked a = unpack(streams.first(first), kMaxSettings, kMaxSettings, settings);
    if (a == Unpacked::TooBig) return fail("it unpacks to more than Serum can hold");
    if (a != Unpacked::Whole || settings.packed != first || settings.size < kFieldsEnd) return fail("its settings are damaged");
    Unpacked b = unpack(streams.subspan(first), kMaxSounds, keepSounds, sounds);
    if (b == Unpacked::TooBig) return fail("it unpacks to more than Serum can hold");
    if (b != Unpacked::Whole || sounds.packed != streams.size() - first) return fail("its tables are damaged");
    return Unfolded{ std::move(settings.bytes), std::move(sounds) };
}

std::string nameIn(Bytes settings) { return fieldText(settings.subspan(kName, kNameSize)); }

// The chunk in a state: as it is (VST3), or in a bank (VST 2 in Cubase).
Bytes chunkOf(Bytes component)
{
    auto bank = findBank(component);
    if (bank) return bank->pluginId == kPluginId ? bank->chunk : Bytes{};
    return component;
}

std::optional<Preset> fromChunk(Bytes chunk, const std::string& otherName, Why* why)
{
    const char* error = "";
    auto unfolded = unfold(chunk, &error);
    if (!unfolded) return refuse(why, Refusal::Broken, error);
    Preset out;
    out.format = Format::Serum1;
    out.plugin = "Serum";
    out.name = nameIn(unfolded->settings);
    if (out.name.empty()) out.name = otherName;
    out.author = fieldText(Bytes(unfolded->settings).subspan(kAuthor, kAuthorSize));
    out.content = std::make_shared<Content>(Content{ SerumSound{ { chunk.begin(), chunk.end() } } });
    return out;
}

// The same number after rounding. Only for sizes a setting has: whole numbers and letters look like tiny or huge ones.
bool nearFloat(uint32_t a, uint32_t b)
{
    auto isSetting = [](float v) { return v == 0 || (std::abs(v) > 1e-6f && std::abs(v) < 1e6f); };
    float x = std::bit_cast<float>(a), y = std::bit_cast<float>(b);
    return isSetting(x) && isSetting(y) && std::abs(x - y) <= 1e-5f * std::max({ 1.0f, std::abs(x), std::abs(y) });
}

// Serum computes some tables anew, which moves their last digits.
bool nearSounds(const Stream& a, const Stream& b)
{
    if (a.size != b.size) return false;
    if (a.hash == b.hash) return true;
    if (a.size > kMaxCompared || a.size % 4) return false;
    for (size_t at = 0; at < a.bytes.size(); at += 4) {
        uint32_t x = le32(a.bytes, at), y = le32(b.bytes, at);
        if (x != y && !(std::abs(std::bit_cast<float>(x) - std::bit_cast<float>(y)) <= 1e-5f)) return false;
    }
    return true;
}

} // namespace

bool isClassId(std::string_view classId)
{
    return lower(classId.substr(0, 14)) == "56535458667358";
}

std::optional<Preset> parse(Bytes file, const std::string& stem, Why* why)
{
    auto program = findProgram(file);
    if (!program) return refuse(why, Refusal::UnknownFormat, "it is no preset of a plug-in that is supported");
    if (program->pluginId != kPluginId) return refuse(why, Refusal::UnknownFormat, "it belongs to another plug-in than Serum, and only Serum's .fxp files are supported");
    if (!program->whole) return refuse(why, Refusal::Broken, "it is cut off");
    std::string name = fieldText(program->name);
    return fromChunk(program->chunk, name.empty() ? stem : name, why);
}

std::optional<Preset> parseState(Bytes component, const std::string& stem, Why* why)
{
    return fromChunk(chunkOf(component), stem, why);
}

std::optional<Header> parseHeader(Bytes start)
{
    auto program = findProgram(start);
    if (!program || program->pluginId != kPluginId) return std::nullopt;
    Header out;
    Stream settings;
    unpack(program->chunk, kMaxSettings, kFieldsEnd, settings);
    out.name = fieldText(program->name);
    if (settings.bytes.size() < kFieldsEnd) return out;
    if (std::string own = nameIn(settings.bytes); !own.empty()) out.name = own;
    out.author = fieldText(Bytes(settings.bytes).subspan(kAuthor, kAuthorSize));
    out.read = true;
    return out;
}

std::optional<State> build(const SerumSound& sound, const State& current, const std::string& name, Why* why)
{
    if (current.component.size() > kMaxState) return refuse(why, Refusal::PluginState, "its present state is too big");
    const char* error = "";
    if (!unfold(chunkOf(current.component), &error)) return refuse(why, Refusal::PluginState, "its present state is not what Serum is known to give");
    State out;
    out.classId = current.classId;
    out.presetName = name;
    out.controller = current.controller;
    auto bank = findBank(current.component);
    out.component = bank ? withChunk(current.component, *bank, sound.chunk) : sound.chunk;
    return out;
}

Comparison compare(const State& meant, const State& readBack)
{
    Comparison out;
    const char* error = "";
    auto wanted = unfold(chunkOf(meant.component), &error, kMaxCompared), found = unfold(chunkOf(readBack.component), &error, kMaxCompared);
    if (!wanted || !found) {
        out.match = found ? Match::CannotTell : Match::Other;
        out.text = found ? "the state that was meant is not one of Serum" : "what Serum gives back cannot be read";
        return out;
    }
    std::string name = nameIn(wanted->settings), now = nameIn(found->settings);
    out.nameTaken = name == now;

    // The settings are mostly single-precision numbers; what each means is not known. Serum converts what an older version saved: it
    // moves values, fills new ones in and clears the rests behind texts, so only a preset of its own version comes back the same.
    Bytes a = wanted->settings, b = found->settings;
    for (size_t at = 0; at + 4 <= std::min(a.size(), b.size()); at += 4) {
        uint32_t x = le32(a, at), y = le32(b, at);
        if (!x && !y) continue;
        ++out.compared;
        if (x == y || nearFloat(x, y)) continue;
        ++out.different;
        if (out.differences.size() < 20) out.differences.push_back("the value at byte " + std::to_string(at));
    }
    ++out.compared;
    const bool sounds = nearSounds(wanted->sounds, found->sounds);
    if (!sounds) {
        ++out.different;
        out.differences.push_back("the tables: " + std::to_string(wanted->sounds.size) + " bytes expected, " + std::to_string(found->sounds.size) + " found");
    }
    out.match = !out.nameTaken ? Match::Other : out.different ? Match::Partly : Match::Same;
    if (out.match == Match::Same) out.text = "Serum holds the preset";
    else if (out.match == Match::Other) out.text = "Serum did not take the preset: it shows \"" + now + "\"";
    else out.text = std::string("Serum took the preset: its name ") + (sounds ? "and tables are" : "is") + " there" + (sounds ? "" : ", its tables are not")
                  + "; " + std::to_string(out.different) + " of " + std::to_string(out.compared)
                  + " values differ, as they do when it was saved by another version, which Serum converts";
    return out;
}

} // namespace cunductor::presets::serum1
