#include "cunductor/render_folder.h"

#include <windows.h>

#include <shlobj.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "internal.h"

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

std::string renderName()
{
    SYSTEMTIME t;
    GetLocalTime(&t);
    char name[64];
    snprintf(name, sizeof name, "render-%04u%02u%02u-%02u%02u%02u-%03u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    return name;
}

bool sameContent(const fs::path& from, const fs::path& to)
{
    std::error_code ec;
    auto left = fs::file_size(from, ec);
    if (ec || !left || fs::file_size(to, ec) != left || ec) return false;
    std::ifstream a(from, std::ios::binary), b(to, std::ios::binary);
    char x[16384], y[sizeof x];
    while (left) {
        const auto n = static_cast<std::streamsize>(left < sizeof x ? left : sizeof x);
        if (!a.read(x, n) || !b.read(y, n) || std::memcmp(x, y, n)) return false;
        left -= n;
    }
    return true;
}

} // namespace

bool isRender(const std::string& file)
{
    const fs::path in = folder();
    if (in.empty()) return false;
    std::error_code ec;
    const fs::path root = fs::weakly_canonical(in, ec);
    if (ec) return false;
    fs::path p = fs::weakly_canonical(pathOf(file), ec);
    if (ec) return false;
    while (p.has_relative_path()) {
        if (!_wcsicmp(p.c_str(), root.c_str())) return true;
        p = p.parent_path();
    }
    return false;
}

namespace {

std::string copyAudio(const std::string& file, bool create, const std::string& listening)
{
    char dir[2048]{};
    if (H->projectDir(dir, sizeof dir) <= 0) return {};
    const fs::path from = pathOf(file);
    fs::path in = pathOf(dir) / L"Audio";
    if (!listening.empty()) in /= L"Cunductor";
    if (!in.is_absolute() || isRender(utf8Of(in))) return {};
    std::error_code ec;
    if (create && fs::is_directory(pathOf(dir), ec)) fs::create_directories(in, ec);
    if (ec || !fs::is_directory(in, ec)) return {};
    const fs::path name = listening.empty() ? from.filename() : pathOf(listening + ".wav");
    fs::path to = in / name;
    for (int n = 2; fs::exists(to, ec); ++n) {
        if (!fs::is_symlink(to, ec) && !ec && sameContent(from, to)) return utf8Of(to);
        to = in / (name.stem().wstring() + L" (" + std::to_wstring(n) + L")" + name.extension().wstring());
    }
    if (!create || ec || !fs::copy_file(from, to, fs::copy_options::none, ec)) return {};
    return utf8Of(to);
}

} // namespace

std::string projectCopy(const std::string& file, bool create) { return copyAudio(file, create, {}); }

std::string keepListening(const std::string& file, const std::string& id)
{
    if (!id.starts_with("listen-") || id.find_first_not_of("listen-0123456789") != id.npos || !isRender(file)) return {};
    return copyAudio(file, true, id);
}

std::string newRenderFolder()
{
    const fs::path in = folder();
    if (in.empty()) return {};
    std::error_code ec;
    fs::create_directories(in, ec);
    if (!fs::is_directory(in, ec)) return {};
    return utf8Of(in / renderName());
}

std::string newRenderPath()
{
    char dir[2048]{};
    if (H->projectDir(dir, sizeof dir) <= 0) return {};
    const fs::path project = pathOf(dir);
    std::error_code ec;
    if (!project.is_absolute() || !fs::is_directory(project, ec)) return {};
    const fs::path in = project / L"Audio" / L"Cunductor";
    if (isRender(utf8Of(in))) return {};
    fs::create_directories(in, ec);
    if (ec || !fs::is_directory(in, ec)) return {};
    const fs::path base = in / renderName();
    fs::path file = base.wstring() + L".wav";
    for (int n = 2; fs::exists(file, ec); ++n)
        file = base.wstring() + L" (" + std::to_wstring(n) + L").wav";
    return ec ? std::string() : utf8Of(file.make_preferred());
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
