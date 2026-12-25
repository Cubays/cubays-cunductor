// One named pipe instance with overlapped calls that end at a deadline or when the mod stops.
#pragma once
#include <windows.h>

#include <string>
#include <string_view>

namespace cunductor::link {

class Pipe {
public:
    enum class Result { Ok, Stopped, TimedOut, Failed };

    explicit Pipe(HANDLE stopEvent) : stop_(stopEvent), io_(CreateEventW(nullptr, TRUE, FALSE, nullptr)) {}
    ~Pipe() { close(); if (io_) CloseHandle(io_); }
    Pipe(const Pipe&) = delete;
    Pipe& operator=(const Pipe&) = delete;

    // Only the current Windows user may open it, and only from this computer. first: fail when the name exists already.
    // Returns a Windows error code, 0 = done.
    DWORD create(const std::wstring& name, bool first);
    Result accept();                                            // waits for a client without a limit
    Result read(std::string& bytes, ULONGLONG deadline);        // some bytes; Failed also when the client is gone
    // honourStop false: the last words to a client while stopping; only the deadline ends it.
    Result write(std::string_view bytes, ULONGLONG deadline, bool honourStop);
    uint32_t client() const;                                    // the process at the other end, 0 = not known
    bool clientGone() const;                                    // any thread, never waits
    // A reply already written stays readable for the client.
    void close();

private:
    Result finish(OVERLAPPED& o, ULONGLONG deadline, bool honourStop, DWORD& done);

    HANDLE stop_;
    HANDLE io_;
    HANDLE pipe_ = INVALID_HANDLE_VALUE;
};

} // namespace cunductor::link
