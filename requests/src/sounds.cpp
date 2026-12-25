#include "sounds.h"

#include <windows.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <future>
#include <map>
#include <memory>

namespace cunductor::requests {
namespace {

constexpr uint64_t kRefreshMs = 60 * 1000;

std::unique_ptr<presets::PresetIndex> g_index;
std::optional<std::vector<presets::Folder>> g_folders;
uint64_t g_refreshed = 0;
bool g_read = false;

using Files = std::map<uint64_t, std::shared_ptr<const SoundFile>>;
std::future<Files> g_reading;
std::shared_ptr<std::atomic<bool>> g_stop;      // of the one above
Files g_files;
std::map<uint64_t, std::string> g_refused;

std::shared_ptr<const SoundFile> readFile(presets::Entry entry)
{
    auto f = std::make_shared<SoundFile>();
    f->preset = presets::readPreset(entry.path, &f->why);
    f->entry = std::move(entry);
    return f;
}

// Ends at most one file later.
void dropFiles()
{
    if (g_stop) *g_stop = true;
    if (g_reading.valid()) g_reading.wait();
    g_reading = {};
    g_files.clear();
}

} // namespace

presets::PresetIndex& sounds()
{
    if (!g_index) {
        g_index = std::make_unique<presets::PresetIndex>(g_folders ? *g_folders : presets::knownFolders(presets::placesOfUser()));
        g_refreshed = GetTickCount64();
        g_read = false;
        g_index->refresh();
    }
    return *g_index;
}

void refreshSounds()
{
    presets::PresetIndex& index = sounds();
    if (GetTickCount64() - g_refreshed < kRefreshMs) return;
    g_refreshed = GetTickCount64();
    index.refresh();
}

bool soundsRead()
{
    if (!g_read) g_read = !sounds().progress().running;
    return g_read;
}

void stopSounds()
{
    dropFiles();
    g_index.reset();
    g_refused.clear();
}

void soundRefused(uint64_t number, const std::string& why) { g_refused[number] = why; }

const std::string* whySoundRefused(uint64_t number)
{
    const auto it = g_refused.find(number);
    return it == g_refused.end() ? nullptr : &it->second;
}

void readSoundFiles(std::vector<uint64_t> numbers)
{
    dropFiles();
    std::vector<presets::Entry> entries;
    for (uint64_t n : numbers)
        if (auto entry = sounds().find(n)) entries.push_back(std::move(*entry));
    if (entries.empty()) return;
    g_stop = std::make_shared<std::atomic<bool>>(false);
    g_reading = std::async(std::launch::async, [entries = std::move(entries), stop = g_stop] {
        Files files;
        for (const presets::Entry& e : entries)
            if (!*stop && !files.contains(e.id)) files[e.id] = readFile(e);
        return files;
    });
}

bool soundFilesRead()
{
    if (!g_reading.valid()) return true;
    if (g_reading.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
    g_files = g_reading.get();
    return true;
}

std::shared_ptr<const SoundFile> soundFile(uint64_t number)
{
    if (const auto f = g_files.find(number); f != g_files.end()) return f->second;
    auto entry = sounds().find(number);
    return entry ? readFile(std::move(*entry)) : nullptr;
}

void useSoundFolders(std::vector<presets::Folder> folders)
{
    stopSounds();
    g_folders = std::move(folders);
}

std::string soundId(uint64_t number)
{
    char id[24];
    snprintf(id, sizeof id, "s-%016llx", (unsigned long long)number);
    return id;
}

std::optional<uint64_t> soundNumber(const std::string& id)
{
    if (id.size() != 18 || !id.starts_with("s-") || id.find_first_not_of("0123456789abcdef", 2) != std::string::npos) return std::nullopt;
    return strtoull(id.c_str() + 2, nullptr, 16);
}

} // namespace cunductor::requests
