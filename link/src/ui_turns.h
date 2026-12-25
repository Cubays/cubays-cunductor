// Requests waiting for Cubase's UI thread.
//
// Cubays runs posted work until none is left, and posted work comes before mouse and keyboard in a message queue. So only one
// turn of all requests is on its way at a time, and the next one is posted after a pause at least as long as the last one took:
// however many clients call in a loop, the UI thread keeps half of its time and gets round to its input in between.
#pragma once
#include <windows.h>

#include <chrono>
#include <functional>
#include <memory>
#include <mutex>

#include "cunductor/messages.h"

namespace cunductor::link {

class UiTurns {
public:
    using Post = std::function<void(void (*)(void*), void*)>;
    using Handle = std::function<Work(const Request&)>;
    using Gone = std::function<bool()>;
    using Clock = std::chrono::steady_clock;    // GetTickCount64 moves in steps of 16 ms: a turn of 10 ms would count as none

    ~UiTurns() { if (free_) CloseHandle(free_); }
    // stopEvent: manual reset, set for good when the mod stops.
    void open(Post post, Handle handle, HANDLE stopEvent);

    // Pipe thread. Takes the request through as many UI turns as its work asks for. Returns the reply, or
    //   code::busy      not finished in request.waitMs, and no turn of it is running or will run
    //   code::started   a turn of it is still running: what comes of it is not known here
    //   code::stopping
    // gone: has the client left? Asked right before each turn, on the UI thread; a request nobody waits for is not run.
    Reply run(const Request& request, const Gone& gone);

private:
    struct Turn {
        enum class State { Queued, Running, Done, Dropped };
        Request request;
        Gone gone;                      // called under the mutex and only while Queued: the pipe is still open then
        State state = State::Queued;    // under the mutex
        Work work;                      // the turn that is running; empty = not begun
        std::optional<Reply> reply;     // written before Done
        HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        ~Turn() { if (done) CloseHandle(done); }
    };

    static void drain(void* self);      // UI thread, from post: one turn
    void step(Turn& turn);
    DWORD wait(HANDLE h, ULONGLONG deadline) const;
    bool rest(Clock::time_point until) const;       // false: the mod stops

    std::mutex mutex_;
    std::shared_ptr<Turn> next_;        // the posted call owns nothing: a post that is dropped leaks nothing
    Clock::time_point notBefore_{};     // end of the pause after the last turn
    HANDLE free_ = CreateEventW(nullptr, FALSE, TRUE, nullptr);     // the right to post
    Post post_;
    Handle handle_;
    HANDLE stop_ = nullptr;
};

} // namespace cunductor::link
