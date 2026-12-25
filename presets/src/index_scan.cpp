#include "index_scan.h"

#include <windows.h>

#include <set>

#include "file_bytes.h"
#include "text.h"

namespace cunductor::presets {
namespace {

constexpr size_t kMaxFiles = 200'000;       // preset files; a large library measured held 23,000
constexpr size_t kMaxFolders = 50'000;
constexpr size_t kMaxNames = 2'000'000;     // files of any kind
constexpr int kMaxDepth = 24;

struct Pending {
    std::wstring path;
    std::string below;      // "a/b" under the preset folder
    int depth = 0;
    bool link = false;
};

using FolderId = std::pair<uint32_t, uint64_t>;

std::optional<FolderId> folderId(const std::wstring& path)
{
    HANDLE folder = CreateFileW(longPath(path).c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (folder == INVALID_HANDLE_VALUE) return std::nullopt;
    BY_HANDLE_FILE_INFORMATION info{};
    BOOL ok = GetFileInformationByHandle(folder, &info);
    CloseHandle(folder);
    if (!ok) return std::nullopt;
    return FolderId{ info.dwVolumeSerialNumber, (uint64_t)info.nFileIndexHigh << 32 | info.nFileIndexLow };
}

} // namespace

Walked walkFolders(const std::vector<Folder>& folders, const Walk& walk, const std::stop_token& stop)
{
    std::set<FolderId> seen;            // where the walk began or followed a link; a loop comes back to one of them
    size_t files = 0, opened = 0, names = 0;
    for (const Folder& root : folders) {
        std::vector<Pending> open{ { root.path, {}, 0, true } };
        while (!open.empty()) {
            Pending here = std::move(open.back());
            open.pop_back();
            if (stop.stop_requested()) return Walked::Stopped;
            if (++opened > kMaxFolders) return Walked::TooMany;
            if (here.link) {
                auto id = folderId(here.path);
                if (!id || !seen.insert(*id).second) continue;
            }
            walk.folder();
            WIN32_FIND_DATAW found;
            HANDLE search = FindFirstFileExW((longPath(here.path) + L"\\*").c_str(), FindExInfoBasic, &found, FindExSearchNameMatch, nullptr,
                                             FIND_FIRST_EX_LARGE_FETCH);
            if (search == INVALID_HANDLE_VALUE) continue;
            Walked result = Walked::Whole;
            do {
                if (stop.stop_requested()) { result = Walked::Stopped; break; }
                if (++names > kMaxNames) { result = Walked::TooMany; break; }
                std::wstring_view name = found.cFileName;
                if (name == L"." || name == L"..") continue;
                std::wstring path = here.path + L"\\" + found.cFileName;
                if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                    if (here.depth + 1 < kMaxDepth)
                        open.push_back({ std::move(path), here.below + (here.below.empty() ? "" : "/") + shown(narrow(name)), here.depth + 1,
                                         (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 });
                    continue;
                }
                auto format = formatOf(name);
                if (!format) continue;
                if (found.dwFileAttributes & (FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_RECALL_ON_OPEN)) {
                    walk.online();
                    continue;
                }
                if (++files > kMaxFiles) { result = Walked::TooMany; break; }
                walk.file({ std::move(path), here.below, (uint64_t)found.ftLastWriteTime.dwHighDateTime << 32 | found.ftLastWriteTime.dwLowDateTime,
                            (uint64_t)found.nFileSizeHigh << 32 | found.nFileSizeLow }, *format);
            } while (FindNextFileW(search, &found));
            FindClose(search);
            if (result != Walked::Whole) return result;
        }
    }
    return Walked::Whole;
}

} // namespace cunductor::presets
