#include "cunductor/render_folder.h"

#include <windows.h>

#include <shlobj.h>

#include <chrono>
#include <cstdio>
#include <filesystem>

namespace cunductor::host {
namespace {

namespace fs = std::filesystem;

constexpr auto kKept = std::chrono::hours(7 * 24);

std::string g_folder;               // of a test

fs::path pathOf(const std::string& utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }
std::string utf8Of(const fs::path& path)
{
    const std::u8string s = path.u8string();
    return std::string(s.begin(), s.end());
}

fs::path folder()
{
    if (!g_folder.empty()) return pathOf(g_folder);
    PWSTR roaming = nullptr;
    fs::path out;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, KF_FLAG_DONT_VERIFY, nullptr, &roaming)) && roaming) out = fs::path(roaming) / L"Cubays" / L"renders" / L"Cunductor";
    CoTaskMemFree(roaming);
    return out;
}

} // namespace

std::string newRenderFolder()
{
    const fs::path in = folder();
    if (in.empty()) return {};
    std::error_code ec;
    fs::create_directories(in, ec);
    if (!fs::is_directory(in, ec)) return {};
    SYSTEMTIME t;
    GetLocalTime(&t);
    char name[64];
    snprintf(name, sizeof name, "render-%04u%02u%02u-%02u%02u%02u-%03u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    return utf8Of(in / name);
}

std::string newRenderPath()
{
    const std::string path = newRenderFolder();
    return path.empty() ? path : path + ".wav";
}

void removeOldRenders()
{
    std::error_code ec;
    const fs::path in = folder();
    if (in.empty()) return;
    const auto before = fs::file_time_type::clock::now() - kKept;
    for (fs::directory_iterator it(in, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code one;
        const fs::path& file = it->path();
        if (!file.filename().wstring().starts_with(L"render-") || it->last_write_time(one) >= before || one) continue;
        if (it->is_directory(one)) fs::remove_all(file, one);
        else if (it->is_regular_file(one) && file.extension() == L".wav") fs::remove(file, one);
    }
}

void useRenderFolder(const std::string& to) { g_folder = to; }

} // namespace cunductor::host
