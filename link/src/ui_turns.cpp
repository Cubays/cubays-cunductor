#include "ui_turns.h"

#include <algorithm>
#include <exception>

namespace cunductor::link {
namespace {

constexpr UiTurns::Clock::duration kShortestPause = std::chrono::milliseconds(5);
constexpr UiTurns::Clock::duration kLongestPause = std::chrono::milliseconds(100);

} // namespace

void UiTurns::open(Post post, Handle handle, HANDLE stopEvent)
{
    post_ = std::move(post);
    handle_ = std::move(handle);
    stop_ = stopEvent;
}

DWORD UiTurns::wait(HANDLE h, ULONGLONG deadline) const
{
    HANDLE events[] = { stop_, h };
    const ULONGLONG now = GetTickCount64();
    return WaitForMultipleObjects(h ? 2 : 1, events, FALSE, now < deadline ? (DWORD)(deadline - now) : 0);
}

bool UiTurns::rest(Clock::time_point until) const
{
    for (auto left = until - Clock::now(); left > Clock::duration::zero(); left = until - Clock::now())
        if (WaitForSingleObject(stop_, (DWORD)std::chrono::ceil<std::chrono::milliseconds>(left).count()) == WAIT_OBJECT_0) return false;
    return true;
}

Reply UiTurns::run(const Request& request, const Gone& gone)
{
    constexpr DWORD kStopped = WAIT_OBJECT_0, kGot = WAIT_OBJECT_0 + 1;
    auto turn = std::make_shared<Turn>();
    if (!turn->done || !free_) return Reply::refused(code::failed);
    turn->request = request;
    turn->gone = gone;
    const ULONGLONG deadline = GetTickCount64() + (DWORD)request.waitMs;
    for (;;) {
        DWORD r = wait(free_, deadline);
        if (r != kGot) return Reply::refused(r == kStopped ? code::stopping : code::busy);
        Clock::time_point pause;
        {
            std::lock_guard lock(mutex_);
            pause = notBefore_;
        }
        if (!rest(pause)) return Reply::refused(code::stopping);

        ResetEvent(turn->done);
        {
            std::lock_guard lock(mutex_);
            turn->state = Turn::State::Queued;
            next_ = turn;
        }
        post_(&UiTurns::drain, this);
        r = wait(turn->done, deadline);
        SetEvent(free_);

        std::lock_guard lock(mutex_);
        switch (turn->state) {
        case Turn::State::Queued:
            if (next_ == turn) next_ = nullptr;
            return Reply::refused(r == kStopped ? code::stopping : code::busy);
        case Turn::State::Running:
            return Reply::refused(r == kStopped ? code::stopping : code::started);
        case Turn::State::Dropped:
            return Reply::refused(code::busy);      // nobody reads it
        case Turn::State::Done:
            if (turn->reply) return std::move(*turn->reply);
        }
    }
}

void UiTurns::step(Turn& turn)
{
    try {
        if (!turn.work) turn.work = handle_(turn.request);
        turn.reply = turn.work ? turn.work() : Reply::refused(code::failed);
    } catch (const std::exception&) {
        turn.reply = Reply::refused(code::failed);
    }
}

void UiTurns::drain(void* self)
{
    auto& turns = *static_cast<UiTurns*>(self);
    if (WaitForSingleObject(turns.stop_, 0) == WAIT_OBJECT_0) return;
    std::shared_ptr<Turn> turn;
    {
        std::lock_guard lock(turns.mutex_);
        turn = std::move(turns.next_);
        turns.next_ = nullptr;
        if (!turn) return;
        const bool gone = turn->gone && turn->gone();
        turn->state = gone ? Turn::State::Dropped : Turn::State::Running;
        if (gone) {
            SetEvent(turn->done);
            return;
        }
    }
    const auto from = Clock::now();
    turns.step(*turn);
    const auto now = Clock::now();
    std::lock_guard lock(turns.mutex_);
    turns.notBefore_ = now + std::clamp(now - from, kShortestPause, kLongestPause);
    turn->state = Turn::State::Done;
    SetEvent(turn->done);
}

} // namespace cunductor::link
