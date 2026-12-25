#include "index_entry.h"

#include <windows.h>

#include <algorithm>

#include "bounded_json.h"
#include "content.h"
#include "file_bytes.h"
#include "serum1.h"
#include "serum2.h"
#include "text.h"
#include "vital.h"
#include "vst3_preset.h"

namespace cunductor::presets {
namespace {

constexpr size_t kVitalHead = 64 * 1024;        // name, author and style came within the first 8 KB of all files seen
constexpr size_t kVst3Whole = 4u << 20;         // the list of parts is at the end of the file

struct Style {
    const char* name;
    std::initializer_list<const char*> words;
};
const Style kStyles[] = {
    { "Bass", { "ba", "bs", "bass", "basses", "sub", "subbass", "reese" } },
    { "Lead", { "ld", "lead", "leads" } },
    { "Pad", { "pd", "pad", "pads" } },
    { "Pluck", { "pl", "pluck", "plucks" } },
    { "Keys", { "ky", "key", "keys", "piano" } },
    { "Synth", { "sy", "synth", "synths" } },
    { "Arp", { "ar", "arp", "arps" } },
    { "Sequence", { "sq", "seq", "sequence", "sequences" } },
    { "Chord", { "ch", "chord", "chords" } },
    { "Bell", { "bl", "bell", "bells" } },
    { "Percussion", { "dr", "drum", "drums", "perc", "percussion", "kick", "snare", "hat" } },
    { "SFX", { "fx", "sfx", "effect", "effects", "riser", "uplifter", "downlifter", "impact" } },
    { "Vocal", { "vo", "vox", "vocal", "vocals" } },
    { "Brass", { "br", "brass" } },
    { "Strings", { "st", "string", "strings" } },
    { "Guitar", { "gt", "gtr", "guitar" } },
    { "Atmosphere", { "at", "atm", "atmo", "atmosphere", "atmospheres" } },
};

std::string styleOf(std::string_view word)
{
    for (const Style& style : kStyles)
        for (const char* known : style.words)
            if (word == known) return style.name;
    return {};
}

bool isLetter(char c) { return (unsigned char)c >= 0x80 || (c >= 'a' && c <= 'z'); }

Listing vitalEntry(const std::wstring& path, Entry& out)
{
    std::vector<uint8_t> bytes;
    if (readStart(path, kVitalHead, bytes) != FileRead::Ok) return Listing::Gone;
    auto head = parseUntil(asText(bytes), "settings");
    bool found = head && head->has("author");       // Vital sorts the members; another program may write the settings first
    if (!found && readWhole(path, kMaxFile, bytes) == FileRead::Ok) head = parseBounded(asText(bytes), nullptr);
    out.headerRead = head && head->isObject();
    if (!out.headerRead) return Listing::Listed;
    if (std::string name = shown((*head)["preset_name"].str()); !name.empty()) out.name = name;
    out.author = shown((*head)["author"].str());
    out.style = shown((*head)["preset_style"].str());
    return Listing::Listed;
}

Listing serum1Entry(const std::wstring& path, Entry& out)
{
    std::vector<uint8_t> bytes;
    if (readStart(path, serum1::kHead, bytes) != FileRead::Ok) return Listing::Gone;
    auto head = serum1::parseHeader(bytes);
    if (!head) return Listing::OtherPlugin;
    out.headerRead = head->read;
    if (!head->name.empty()) out.name = head->name;
    out.author = head->author;
    return Listing::Listed;
}

Listing serum2Entry(const std::wstring& path, Entry& out)
{
    std::vector<uint8_t> bytes;
    if (readStart(path, serum2::kHead, bytes) != FileRead::Ok) return Listing::Gone;
    auto head = serum2::parseHeader(bytes);
    out.headerRead = head.has_value();
    if (!head) return Listing::Listed;
    if (!head->name.empty()) out.name = head->name;
    out.author = head->author;
    out.tags = head->tags;
    return Listing::Listed;
}

Listing vst3Entry(const std::wstring& path, Entry& out)
{
    // Its folders are <maker>/<plug-in>/...
    size_t slash = out.folder.find('/');
    if (slash != std::string::npos) out.plugin = out.folder.substr(slash + 1, out.folder.find('/', slash + 1) - slash - 1);
    std::vector<uint8_t> bytes;
    FileRead read = readWhole(path, kVst3Whole, bytes);
    if (read == FileRead::Failed) return Listing::Gone;
    auto parts = findVst3Preset(bytes, nullptr);
    out.headerRead = parts.has_value();
    if (!parts) return Listing::Listed;
    out.noState = noStateIn(*parts);
    if (lower(parts->classId) == lower(vital::kClassId)) out.plugin = "Vital";
    else if (serum1::isClassId(parts->classId)) out.plugin = "Serum";
    else if (lower(parts->classId) == lower(serum2::kClassId)) out.plugin = "Serum 2";
    else if (std::string name = infoValue(parts->info, "PlugInName"); !name.empty()) out.plugin = name;
    out.style = infoValue(parts->info, "MusicalCategory");
    for (const char* id : { "MusicalStyle", "MusicalCharacter" })
        if (std::string tag = infoValue(parts->info, id); !tag.empty()) out.tags += (out.tags.empty() ? "" : ", ") + tag;
    return Listing::Listed;
}

} // namespace

std::optional<Format> formatOf(std::wstring_view fileName)
{
    static constexpr std::pair<const wchar_t*, Format> kEndings[] = {
        { L".vital", Format::Vital }, { L".vstpreset", Format::VstPreset }, { L".fxp", Format::Serum1 }, { L".SerumPreset", Format::Serum2 } };
    size_t dot = fileName.rfind(L'.');
    if (dot == fileName.npos) return std::nullopt;
    for (const auto& [ending, format] : kEndings)
        if (CompareStringOrdinal(fileName.data() + dot, (int)(fileName.size() - dot), ending, -1, TRUE) == CSTR_EQUAL) return format;
    return std::nullopt;
}

uint64_t idOf(const std::wstring& path)
{
    uint64_t hash = 14695981039346656037ull;
    for (char c : lower(narrow(path))) hash = (hash ^ (unsigned char)c) * 1099511628211ull;
    return hash ? hash : 1;
}

std::string guessStyle(std::string_view name, std::string_view folder)
{
    std::string text = lower(name);
    size_t from = text.find_first_not_of(" [(");
    if (from != std::string::npos) {
        size_t to = from;
        while (to < text.size() && isLetter(text[to])) ++to;
        std::string word = text.substr(from, to - from);
        // Two letters mean something only as a mark of their own: "BA Growl", "[BA] Growl", "BA_Growl"; not "At-Home" or "St. Elmo".
        bool marked = to < text.size() && std::string_view(" ]_-").find(text[to]) != std::string_view::npos
                   && std::all_of(name.begin() + from, name.begin() + to, [](char c) { return c >= 'A' && c <= 'Z'; });
        if (word.size() > 2 || marked)
            if (std::string style = styleOf(word); !style.empty()) return style;
    }
    std::string last = lower(folder.substr(folder.rfind('/') + 1));
    return last.size() > 2 ? styleOf(last) : std::string();
}

Listing readEntry(const FoundFile& file, Format format, Entry& out)
{
    out = {};
    out.id = idOf(file.path);
    out.format = format;
    out.name = fileStem(file.path);
    out.folder = file.folder;
    out.path = file.path;
    out.changed = file.changed;
    out.size = file.size;
    Listing result = Listing::Listed;
    switch (format) {
    case Format::Vital: out.plugin = "Vital"; result = vitalEntry(file.path, out); break;
    case Format::Serum1: out.plugin = "Serum"; result = serum1Entry(file.path, out); break;
    case Format::Serum2: out.plugin = "Serum 2"; result = serum2Entry(file.path, out); break;
    case Format::VstPreset: result = vst3Entry(file.path, out); break;
    }
    if (result == Listing::Listed && out.style.empty()) {
        out.style = guessStyle(out.name, out.folder);
        out.styleGuessed = !out.style.empty();
    }
    return result;
}

} // namespace cunductor::presets
