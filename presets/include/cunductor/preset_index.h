// The presets on this computer: found in the folders the plug-ins use, kept in memory, searched by words.
#pragma once
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "cunductor/preset.h"

namespace cunductor::presets {

// The folders of the Windows user everything else is looked up from; a test gives its own.
struct Places {
    std::wstring documents, roaming, programData;
};
Places placesOfUser();

struct Folder {
    std::string of;                 // whose folder: "Vital", "Serum", "Serum 2", "VST3 presets"
    std::wstring path;
    bool fromSettings = false;      // the plug-in's own settings name it; false = the usual place
};
// The preset folders that exist.
std::vector<Folder> knownFolders(const Places& places);

struct Entry {
    uint64_t id = 0;                // of the path: the same in every run
    Format format = Format::Vital;
    std::string plugin, name, author, style;
    std::string tags;               // separated by ", "
    std::string folder;             // below the preset folder, with '/'
    bool styleGuessed = false;      // taken from the name or folder ("BA ...", "Lead - ..."): the file has none
    bool headerRead = true;         // false = damaged or locked; it is listed by its file name
    const char* noState = nullptr;  // why no state of the plug-in can be had from it, as far as the listing can tell
    std::wstring path;
    uint64_t changed = 0, size = 0;
};

struct Query {
    std::string words;              // every word must occur in name, author, style, tags, folder or plug-in; any case
    std::string plugin, style;      // the whole value, any case; "" = any
    std::string author, folder;     // a part of it, any case
    size_t first = 0, max = 50;     // up to 200
    uint64_t revision = 0;          // of the page before, 0 = none
};

using Counts = std::vector<std::pair<std::string, size_t>>;     // most first

struct Page {
    std::vector<Entry> entries;     // hits in the name first, then by name
    size_t total = 0;               // all hits
    size_t next = 0;                // `first` of the next page, 0 = this was the last
    uint64_t revision = 0;          // the same as long as the index holds the same presets
    bool moved = false;             // the index changed since Query::revision: pages may overlap, begin again
    Counts plugins, styles, authors;    // of all hits
};

struct Progress {
    bool running = false;
    bool complete = false;          // the last run got to its end
    size_t folders = 0, seen = 0;   // looked into; preset files met so far
    size_t read = 0, kept = 0;      // files opened; taken over unchanged from the run before
    size_t unreadable = 0;          // listed by file name only
    size_t online = 0;              // left out: reading them would download them
    size_t otherPlugin = 0;         // left out: .fxp of another plug-in
    bool tooMany = false;           // a limit ended the run early
    double seconds = 0;
};

class Catalog;

// refresh, stop, progress, search and find: any thread, none waits for the disk. The destructor stops the run and waits for the
// file it is reading.
class PresetIndex {
public:
    explicit PresetIndex(std::vector<Folder> folders);
    ~PresetIndex();
    PresetIndex(const PresetIndex&) = delete;
    PresetIndex& operator=(const PresetIndex&) = delete;

    void refresh();                 // one run in the background; opens only files that are new or changed. Nothing if one is under way
    void stop();                    // the run ends before the next file; what was known before stays
    bool wait(int milliseconds);    // until no run is under way; false = still running

    Progress progress() const;
    Page search(const Query& query) const;
    std::optional<Entry> find(uint64_t id) const;

private:
    void run(std::stop_token stop);
    void publish(std::vector<Entry> entries);
    std::shared_ptr<const Catalog> catalog() const;

    const std::vector<Folder> folders_;
    mutable std::mutex lock_;
    std::condition_variable idle_;
    std::shared_ptr<const Catalog> catalog_;
    Progress progress_;
    std::jthread worker_;           // last: it ends before the members it uses
};

} // namespace cunductor::presets
