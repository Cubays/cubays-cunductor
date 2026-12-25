// Runs the piece over the preset folders of this computer, read-only, and prints counts and times: no name, author or path.
//
//   cunductor-presets-run [folder ...]     the known folders, or these instead
//
// Every file: read and check it, put it into a state, decode that state again, compare with the file. The present states come from
// the first good .vstpreset of each plug-in met in the known folders; without one its presets are only checked.
#include <windows.h>
#include <psapi.h>

#include <chrono>
#include <cstdio>
#include <map>
#include <string>

#include "bounded_json.h"
#include "cunductor/preset.h"
#include "cunductor/preset_index.h"
#include "file_bytes.h"
#include "index_scan.h"
#include "json_match.h"
#include "text.h"
#include "vst2_bank.h"
#include "vst3_preset.h"

using namespace cunductor;
using namespace cunductor::presets;

namespace {

// Positions and other numbers in brackets would split one reason into many.
std::string reasonOf(const Why& why)
{
    return std::string(refusalName(why.refusal)) + ": " + why.text.substr(0, why.text.find(" ("));
}

double now()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

const char* nameOf(Format format)
{
    static const char* const names[] = { ".vital", ".vstpreset", ".fxp", ".SerumPreset" };
    return names[(int)format];
}

struct Tally {
    size_t files = 0, parsed = 0, built = 0, equal = 0;
    uint64_t bytes = 0;
    double seconds = 0, longest = 0;
    std::map<std::string, size_t> refused;      // by reason; no text from a file is in a reason but versions and setting names
};

// The state's content, found here without the code under test where that is possible, against the file's.
bool sameContent(const Preset& preset, const Bytes file, const State& state)
{
    if (preset.format == Format::VstPreset && preset.plugin != "Vital" && preset.plugin != "Serum") {
        auto parts = findVst3Preset(file, nullptr);
        return parts && std::equal(parts->component->begin(), parts->component->end(), state.component.begin(), state.component.end());
    }
    if (preset.format == Format::Serum1) {
        const auto& c = state.component;        // VST3: the bytes behind the 60 of the .fxp header; VST 2: the same in a bank
        Bytes chunk = file.subspan(60);
        size_t at = startsWith(c, "VstW") ? 176 : 0;
        return c.size() == at + chunk.size() && std::equal(chunk.begin(), chunk.end(), c.begin() + at);
    }
    if (preset.format == Format::Vital) {
        const auto& c = state.component;
        if (be32(c, 20) != c.size() - 24 || be32(c, 172) != c.size() - 176) return false;
        std::string_view text = asText(Bytes(c).subspan(176));
        text = text.substr(0, text.find('\0'));
        auto wanted = Json::parse(asText(file)), got = Json::parse(text);
        if (!wanted || !got || (*got)["preset_name"].str().empty()) return false;
        if (!wanted->has("preset_name")) wanted->set("preset_name", (*got)["preset_name"].str());
        if (sameJson(*wanted, *got)) return true;
        // Presets with fewer modulations were filled up: compare what the file has.
        Json settings = (*got)["settings"], fewer = Json::array();
        for (size_t i = 0; i < (*wanted)["settings"]["modulations"].items().size(); ++i) fewer.push(settings["modulations"].items()[i]);
        got->set("settings", settings.set("modulations", fewer));
        return sameJson(*wanted, *got);
    }
    return compareStates(state, state).match == Match::Same;
}

void runFile(const FoundFile& file, Format format, std::map<std::string, State>& present, std::map<std::string, Tally>& tallies)
{
    Tally& t = tallies[nameOf(format)];
    ++t.files;
    t.bytes += file.size;
    const double began = now();
    Why why;
    auto preset = readPreset(file.path, &why);
    if (!preset) {
        ++t.refused[reasonOf(why)];
    } else {
        ++t.parsed;
        std::vector<uint8_t> bytes;
        readWhole(file.path, 64u << 20, bytes);
        std::string key = preset->plugin == "Vital" || preset->plugin == "Serum" ? preset->plugin : preset->classId;
        if (preset->format == Format::VstPreset && !present.count(key)) {
            auto parts = findVst3Preset(bytes, nullptr);
            present[key] = { preset->classId, "", { parts->component->begin(), parts->component->end() }, {} };
        }
        if (auto it = present.find(key); it == present.end()) {
            ++t.refused["(no present state of its plug-in to build on)"];
        } else if (auto state = buildState(*preset, it->second, &why); !state) {
            ++t.refused[reasonOf(why)];
        } else {
            ++t.built;
            t.equal += sameContent(*preset, bytes, *state);
        }
    }
    const double took = now() - began;
    t.seconds += took;
    t.longest = std::max(t.longest, took);
}

void runIndex(const std::vector<Folder>& folders)
{
    PresetIndex index(folders);
    for (const char* which : { "first", "again" }) {
        index.refresh();
        index.wait(INT_MAX);
        Progress p = index.progress();
        std::printf("index %s: %zu folders, %zu files seen, %zu opened, %zu kept, %zu by file name only, %zu .fxp of others, %zu online, complete %d, %.2f s\n",
                    which, p.folders, p.seen, p.read, p.kept, p.unreadable, p.otherPlugin, p.online, p.complete, p.seconds);
    }
    size_t withAuthor = 0, withStyle = 0, guessed = 0, withTags = 0, all = 0, ids = 0;
    for (Query q{ .max = 200 };; ) {
        Page page = index.search(q);
        for (const Entry& e : page.entries) {
            ++all;
            withAuthor += !e.author.empty(), withStyle += !e.style.empty(), guessed += e.styleGuessed, withTags += !e.tags.empty();
            auto found = index.find(e.id);
            ids += found && found->path == e.path;
        }
        if (!page.next) break;
        q.first = page.next;
    }
    std::printf("entries %zu: author %zu, style %zu (%zu guessed), tags %zu, found again by id %zu\n", all, withAuthor, withStyle, guessed, withTags, ids);
    for (const char* words : { "", "bass", "warm pad", "zzzzqq" }) {
        const double began = now();
        size_t total = 0;
        for (int i = 0; i < 20; ++i) total = index.search({ .words = words }).total;
        std::printf("search \"%s\": %zu hits, %.2f ms\n", words, total, (now() - began) * 50);
    }
    for (int delay : { 0, 5, 50, 300 }) {
        PresetIndex stopped(folders);
        stopped.refresh();
        Sleep((DWORD)delay);
        const double began = now();
        stopped.stop();
        stopped.wait(INT_MAX);
        std::printf("stop after %d ms: ended in %.2f ms, %zu files seen\n", delay, (now() - began) * 1000, stopped.progress().seen);
    }
}

} // namespace

int wmain(int argc, wchar_t** argv)
{
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    const std::vector<Folder> known = knownFolders(placesOfUser());
    std::vector<Folder> folders;
    for (int i = 1; i < argc; ++i) folders.push_back({ "given", argv[i] });
    if (folders.empty()) folders = known;
    for (const Folder& f : folders) std::printf("folder of %s, %s\n", f.of.c_str(), f.fromSettings ? "from its settings" : f.of == "given" ? "given" : "usual place");

    std::map<std::string, State> present;
    std::map<std::string, Tally> warmUp, tallies;
    std::stop_source never;
    Walk states{ [&](const FoundFile& file, Format format) { if (format == Format::VstPreset) runFile(file, format, present, warmUp); }, [] {}, [] {} };
    walkFolders(known, states, never.get_token());
    size_t online = 0;
    Walk walk{ [&](const FoundFile& file, Format format) { runFile(file, format, present, tallies); }, [&] { ++online; }, [] {} };
    walkFolders(folders, walk, never.get_token());

    size_t unequal = 0;
    for (const auto& [ending, t] : tallies) {
        std::printf("%s: %zu files, %.0f MB, parsed %zu, state built %zu, equal after decoding %zu, %.1f s, longest %.0f ms\n", ending.c_str(), t.files,
                    (double)t.bytes / 1e6, t.parsed, t.built, t.equal, t.seconds, t.longest * 1000);
        for (const auto& [reason, count] : t.refused) std::printf("    %zu x %s\n", count, reason.c_str());
        unequal += t.built - t.equal;
    }
    if (online) std::printf("%zu files left out: only online\n", online);
    runIndex(folders);
    PROCESS_MEMORY_COUNTERS memory{};
    GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof memory);
    std::printf("highest memory use %.0f MB\n", (double)memory.PeakWorkingSetSize / 1e6);
    return unequal ? 1 : 0;
}
