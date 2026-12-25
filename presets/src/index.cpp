#include "cunductor/preset_index.h"

#include <windows.h>

#include <algorithm>
#include <chrono>

#include "index_entry.h"
#include "index_scan.h"
#include "index_search.h"

namespace cunductor::presets {
namespace {

bool sameEntry(const Entry& a, const Entry& b)
{
    return a.path == b.path && a.changed == b.changed && a.size == b.size && a.headerRead == b.headerRead;
}

} // namespace

PresetIndex::PresetIndex(std::vector<Folder> folders)
    : folders_(std::move(folders)), catalog_(std::make_shared<Catalog>(std::vector<Entry>{}, 0)) {}

PresetIndex::~PresetIndex()
{
    stop();
}

void PresetIndex::refresh()
{
    std::jthread ended;     // joined after the lock is released
    std::lock_guard hold(lock_);
    if (progress_.running) return;
    ended = std::move(worker_);
    progress_ = {};
    progress_.running = true;
    worker_ = std::jthread([this](std::stop_token stop) { run(stop); });
}

void PresetIndex::stop()
{
    std::lock_guard hold(lock_);
    worker_.request_stop();
}

bool PresetIndex::wait(int milliseconds)
{
    std::unique_lock hold(lock_);
    return idle_.wait_for(hold, std::chrono::milliseconds(milliseconds), [this] { return !progress_.running; });
}

Progress PresetIndex::progress() const
{
    std::lock_guard hold(lock_);
    return progress_;
}

std::shared_ptr<const Catalog> PresetIndex::catalog() const
{
    std::lock_guard hold(lock_);
    return catalog_;
}

Page PresetIndex::search(const Query& query) const
{
    return catalog()->search(query);
}

std::optional<Entry> PresetIndex::find(uint64_t id) const
{
    auto known = catalog();
    const Entry* e = known->find(id);
    return e ? std::optional(*e) : std::nullopt;
}

// A new revision only when something is different: a page asked for after an idle refresh follows on the one before.
void PresetIndex::publish(std::vector<Entry> entries)
{
    auto before = catalog();
    auto next = std::make_shared<Catalog>(std::move(entries), before->revision() + 1);
    if (before->revision() && std::equal(next->entries().begin(), next->entries().end(), before->entries().begin(), before->entries().end(), sameEntry)) return;
    std::lock_guard hold(lock_);
    catalog_ = std::move(next);
}

void PresetIndex::run(std::stop_token stop)
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);     // audio comes first
    const auto began = std::chrono::steady_clock::now();
    auto seconds = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count(); };
    auto note = [&](size_t Progress::*what) {
        std::lock_guard hold(lock_);
        ++(progress_.*what);
        progress_.seconds = seconds();
    };

    const auto before = catalog();
    std::vector<Entry> entries;
    Walk walk;
    walk.folder = [&] { note(&Progress::folders); };
    walk.online = [&] { note(&Progress::online); };
    walk.file = [&](const FoundFile& file, Format format) {
        note(&Progress::seen);
        const Entry* known = before->findPath(file.path);
        if (known && known->changed == file.changed && known->size == file.size && known->headerRead) {
            entries.push_back(*known);
            note(&Progress::kept);
            return;
        }
        Entry entry;
        note(&Progress::read);
        switch (readEntry(file, format, entry)) {
        case Listing::Listed:
            if (!entry.headerRead) note(&Progress::unreadable);
            entries.push_back(std::move(entry));
            break;
        case Listing::OtherPlugin: note(&Progress::otherPlugin); break;
        case Listing::Gone: break;      // deleted or locked since the folder was listed
        }
    };
    Walked walked = Walked::Stopped;
    try {
        walked = walkFolders(folders_, walk, stop);
        // A run that was stopped would lose what it did not reach; without an index yet, a part of one is better than none.
        if (walked != Walked::Stopped || (before->entries().empty() && !entries.empty())) publish(std::move(entries));
    } catch (const std::bad_alloc&) {
        walked = Walked::TooMany;
    }
    // The last thing: after it the owner may destroy the index (it still joins this thread).
    std::lock_guard hold(lock_);
    progress_.running = false;
    progress_.complete = walked == Walked::Whole;
    progress_.tooMany = walked == Walked::TooMany;
    progress_.seconds = seconds();
    idle_.notify_all();
}

} // namespace cunductor::presets
