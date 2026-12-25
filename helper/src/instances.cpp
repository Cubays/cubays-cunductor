#include "instances.h"

#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cstdio>

namespace cunductor::helper {
namespace {

std::string utf8(const std::wstring& w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

bool startTime(uint32_t pid, FILETIME& out)
{
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return false;
    FILETIME exit, kernel, user;
    DWORD code = 0;
    bool ok = GetProcessTimes(p, &out, &exit, &kernel, &user) && GetExitCodeProcess(p, &code) && code == STILL_ACTIVE;
    CloseHandle(p);
    return ok;
}

std::string idOf(uint32_t pid, const FILETIME& start)
{
    char buf[40];
    snprintf(buf, sizeof buf, "c%u-%05x", pid, (unsigned)((((uint64_t)start.dwHighDateTime << 32 | start.dwLowDateTime) / 10000) & 0xFFFFF));
    return buf;
}

std::string localTime(const FILETIME& t)
{
    FILETIME local;
    SYSTEMTIME s;
    if (!FileTimeToLocalFileTime(&t, &local) || !FileTimeToSystemTime(&local, &s)) return {};
    char buf[32];
    snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d", s.wYear, s.wMonth, s.wDay, s.wHour, s.wMinute);
    return buf;
}

} // namespace

bool isCubaseProgram(const std::wstring& exe)
{
    static const std::wstring name = L"cubase", ext = L".exe";
    if (exe.size() <= name.size() + ext.size()) return false;
    if (_wcsnicmp(exe.c_str(), name.c_str(), name.size()) != 0) return false;
    if (_wcsicmp(exe.c_str() + exe.size() - ext.size(), ext.c_str()) != 0) return false;
    wchar_t next = exe[name.size()];
    return next == L' ' || (next >= L'0' && next <= L'9');
}

std::vector<Instance> findInstances()
{
    std::vector<Instance> out;
    DWORD mySession = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &mySession);
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return out;
    std::vector<PROCESSENTRY32W> found;
    PROCESSENTRY32W e{};
    e.dwSize = sizeof e;
    for (BOOL ok = Process32FirstW(snap, &e); ok; ok = Process32NextW(snap, &e))
        if (isCubaseProgram(e.szExeFile)) found.push_back(e);
    CloseHandle(snap);

    for (const PROCESSENTRY32W& p : found) {
        // Cubase starts itself again for some of its own jobs: only the first one is the program the user sees.
        if (std::any_of(found.begin(), found.end(), [&](const PROCESSENTRY32W& q) { return q.th32ProcessID == p.th32ParentProcessID; })) continue;
        DWORD session = 0;
        if (!ProcessIdToSessionId(p.th32ProcessID, &session) || session != mySession) continue;
        FILETIME start;
        if (!startTime(p.th32ProcessID, start)) continue;
        std::wstring exe = p.szExeFile;
        out.push_back({ idOf(p.th32ProcessID, start), p.th32ProcessID, utf8(exe.substr(0, exe.size() - 4)), localTime(start) });
    }
    std::sort(out.begin(), out.end(), [](const Instance& a, const Instance& b) { return a.started != b.started ? a.started < b.started : a.pid < b.pid; });
    return out;
}

bool stillRunning(const Instance& i)
{
    FILETIME start;
    return startTime(i.pid, start) && idOf(i.pid, start) == i.id;
}

} // namespace cunductor::helper
