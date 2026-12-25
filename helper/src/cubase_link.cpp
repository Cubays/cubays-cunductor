#include "cubase_link.h"

#include "cunductor/frame.h"

namespace cunductor::helper {
namespace {

constexpr DWORD kExtraMs = 1000;        // on top of the time the mod waits for Cubase

struct Handle {
    HANDLE h = nullptr;
    ~Handle() { if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h); }
};

DWORD left(ULONGLONG deadline)
{
    ULONGLONG now = GetTickCount64();
    return deadline > now ? (DWORD)(deadline - now) : 0;
}

Outcome connect(const std::wstring& name, uint32_t pid, ULONGLONG deadline, HANDLE& pipe)
{
    for (;;) {
        // Identification only: the server learns who asks and cannot act as that user.
        pipe = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                           FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
        if (pipe != INVALID_HANDLE_VALUE) break;
        DWORD e = GetLastError();
        if (e == ERROR_ACCESS_DENIED) return Outcome::NoAccess;
        if (e != ERROR_PIPE_BUSY) return Outcome::NoCunductor;
        if (!left(deadline)) return Outcome::NoAnswer;
        WaitNamedPipeW(name.c_str(), left(deadline) < 50 ? 1 : 50);
    }
    // The name alone proves nothing: another program could have taken it.
    ULONG server = 0;
    if (!GetNamedPipeServerProcessId(pipe, &server) || server != pid) return Outcome::NoCunductor;
    return Outcome::Answered;
}

// One overlapped call; false = it failed, ran out of time or was cancelled (outcome says which).
bool transfer(HANDLE pipe, OVERLAPPED& o, BOOL started, ULONGLONG deadline, HANDLE cancel, DWORD& done, Outcome& outcome)
{
    outcome = Outcome::Lost;
    if (!started && GetLastError() != ERROR_IO_PENDING) return false;
    HANDLE events[] = { o.hEvent, cancel };
    DWORD r = WaitForMultipleObjects(cancel ? 2 : 1, events, FALSE, left(deadline));
    if (r != WAIT_OBJECT_0) CancelIoEx(pipe, &o);
    if (GetOverlappedResult(pipe, &o, &done, TRUE)) return true;
    if (r == WAIT_OBJECT_0 + 1) outcome = Outcome::Cancelled;
    if (r == WAIT_TIMEOUT) outcome = Outcome::NoAnswer;
    return false;
}

Answer exchange(const Instance& instance, const Request& request, HANDLE cancel)
{
    const ULONGLONG deadline = GetTickCount64() + (DWORD)request.waitMs + kExtraMs;
    Handle pipe, io;
    io.h = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    Answer a;
    a.outcome = connect(pipeName(instance.pid), instance.pid, deadline, pipe.h);
    if (a.outcome != Outcome::Answered) return a;

    std::string line = encode(request);
    DWORD done = 0;
    OVERLAPPED o{};
    o.hEvent = io.h;
    // Shorter than the pipe's buffer, so it goes in one piece. A mod that is just stopping may have answered without reading
    // it: go on and read either way.
    if (!transfer(pipe.h, o, WriteFile(pipe.h, line.data(), (DWORD)line.size(), nullptr, &o), deadline, cancel, done, a.outcome) &&
        a.outcome != Outcome::Lost)
        return a;

    LineReader reader(kMaxReplyLine);
    LineReader::Result got;
    char buf[8192];
    while ((got = reader.next(line)) == LineReader::Result::NeedMore) {
        o = {};
        o.hEvent = io.h;
        ResetEvent(io.h);
        if (!transfer(pipe.h, o, ReadFile(pipe.h, buf, sizeof buf, nullptr, &o), deadline, cancel, done, a.outcome)) return a;
        reader.feed({ buf, done });
    }
    a.outcome = Outcome::Answered;
    std::string why = got == LineReader::Result::Line ? decode(line, a.reply) : code::badRequest;
    if (!why.empty()) a.reply = Reply::refused(why == code::otherVersion ? code::otherVersion : code::failed);
    return a;
}

} // namespace

Answer ask(const Instance& instance, const Request& request, HANDLE cancel)
{
    Answer a = exchange(instance, request, cancel);
    if (a.outcome != Outcome::Answered && a.outcome != Outcome::Cancelled && !stillRunning(instance)) a.outcome = Outcome::Closed;
    return a;
}

} // namespace cunductor::helper
