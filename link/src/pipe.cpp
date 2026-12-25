#include "pipe.h"

#include <sddl.h>

#include <vector>

namespace cunductor::link {
namespace {

constexpr DWORD kBuffer = 64 * 1024;        // a reply up to this size is handed over without waiting for the client

// A descriptor whose only entry is the user this process runs as; protected, so nothing is inherited.
PSECURITY_DESCRIPTOR currentUserOnly()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return nullptr;
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    std::vector<BYTE> user(size);
    BOOL ok = size && GetTokenInformation(token, TokenUser, user.data(), size, &size);
    CloseHandle(token);
    LPWSTR sid = nullptr;
    if (!ok || !ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(user.data())->User.Sid, &sid)) return nullptr;
    std::wstring sddl = std::wstring(L"D:P(A;;GA;;;") + sid + L")";
    LocalFree(sid);
    PSECURITY_DESCRIPTOR sd = nullptr;
    ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &sd, nullptr);
    return sd;
}

DWORD left(ULONGLONG deadline)
{
    ULONGLONG now = GetTickCount64();
    return deadline > now ? (DWORD)(deadline - now) : 0;
}

} // namespace

DWORD Pipe::create(const std::wstring& name, bool first)
{
    if (!io_) return ERROR_NOT_ENOUGH_MEMORY;
    PSECURITY_DESCRIPTOR sd = currentUserOnly();
    if (!sd) return GetLastError() ? GetLastError() : ERROR_INVALID_SECURITY_DESCR;
    SECURITY_ATTRIBUTES sa{ sizeof sa, sd, FALSE };
    pipe_ = CreateNamedPipeW(name.c_str(),
                             PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | (first ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0),
                             PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
                             PIPE_UNLIMITED_INSTANCES, kBuffer, kBuffer, 0, &sa);
    DWORD error = pipe_ == INVALID_HANDLE_VALUE ? GetLastError() : 0;
    LocalFree(sd);
    return error;
}

Pipe::Result Pipe::finish(OVERLAPPED& o, ULONGLONG deadline, bool honourStop, DWORD& done)
{
    HANDLE events[] = { io_, stop_ };
    DWORD r = WaitForMultipleObjects(honourStop ? 2 : 1, events, FALSE, deadline == MAXULONGLONG ? INFINITE : left(deadline));
    if (r != WAIT_OBJECT_0) CancelIoEx(pipe_, &o);
    // Waits for the cancel to land: o and the caller's buffer are in use until then.
    BOOL ok = GetOverlappedResult(pipe_, &o, &done, TRUE);
    if (ok) return Result::Ok;                              // it finished after all
    return r == WAIT_OBJECT_0 + 1 ? Result::Stopped : r == WAIT_TIMEOUT ? Result::TimedOut : Result::Failed;
}

Pipe::Result Pipe::accept()
{
    OVERLAPPED o{};
    o.hEvent = io_;
    ResetEvent(io_);
    if (ConnectNamedPipe(pipe_, &o)) return Result::Ok;
    DWORD done = 0, e = GetLastError();
    if (e == ERROR_PIPE_CONNECTED) return Result::Ok;
    return e == ERROR_IO_PENDING ? finish(o, MAXULONGLONG, true, done) : Result::Failed;
}

Pipe::Result Pipe::read(std::string& bytes, ULONGLONG deadline)
{
    char buf[4096];
    OVERLAPPED o{};
    o.hEvent = io_;
    ResetEvent(io_);
    if (!ReadFile(pipe_, buf, sizeof buf, nullptr, &o) && GetLastError() != ERROR_IO_PENDING) return Result::Failed;
    DWORD done = 0;
    Result r = finish(o, deadline, true, done);
    if (r == Result::Ok) bytes.assign(buf, done);
    return r;
}

Pipe::Result Pipe::write(std::string_view bytes, ULONGLONG deadline, bool honourStop)
{
    while (!bytes.empty()) {
        OVERLAPPED o{};
        o.hEvent = io_;
        ResetEvent(io_);
        if (!WriteFile(pipe_, bytes.data(), (DWORD)bytes.size(), nullptr, &o) && GetLastError() != ERROR_IO_PENDING)
            return Result::Failed;
        DWORD done = 0;
        Result r = finish(o, deadline, honourStop, done);
        if (r != Result::Ok) return r;
        bytes.remove_prefix(done);
    }
    return Result::Ok;
}

uint32_t Pipe::client() const
{
    ULONG process = 0;
    return GetNamedPipeClientProcessId(pipe_, &process) ? process : 0;
}

bool Pipe::clientGone() const
{
    return !PeekNamedPipe(pipe_, nullptr, 0, nullptr, nullptr, nullptr);
}

void Pipe::close()
{
    if (pipe_ == INVALID_HANDLE_VALUE) return;
    CloseHandle(pipe_);         // not DisconnectNamedPipe: that would throw away a reply the client has not read yet
    pipe_ = INVALID_HANDLE_VALUE;
}

} // namespace cunductor::link
