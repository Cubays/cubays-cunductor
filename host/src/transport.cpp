#include "cunductor/transport.h"

#include <windows.h>

#include <atomic>

#include "cunductor/host.h"
#include "internal.h"
#include "song_api.h"

namespace cunductor::host {
namespace {

PTP_TIMER g_watch = nullptr;
std::atomic<void (*)()> g_watchFn{ nullptr };

void CALLBACK watched(PTP_CALLBACK_INSTANCE, void*, PTP_TIMER)
{
    postToUi([](void*) { if (auto fn = g_watchFn.exchange(nullptr)) fn(); }, nullptr);
}

} // namespace

std::optional<Transport> readTransport()
{
    CuSongTransport t{ sizeof t };
    if (!S || S->transport(&t) != CU_SONG_OK) return std::nullopt;
    return Transport{ (t.flags & CU_SONG_PLAYING) != 0, (t.flags & CU_SONG_RECORDING_ON) != 0, (t.flags & CU_SONG_CYCLE) != 0,
                      t.positionPpq, t.positionSeconds, t.leftPpq, t.rightPpq };
}

Outcome startPlaying() { return S ? songOutcome(S->play(H)) : Outcome{ false, songMissing() }; }
Outcome stopPlaying() { return S ? songOutcome(S->stop(H)) : Outcome{ false, songMissing() }; }
Outcome locate(double ppq) { return S ? songOutcome(S->locate(H, ppq)) : Outcome{ false, songMissing() }; }
Outcome setLocators(double left, double right) { return S ? songOutcome(S->setLocators(H, left, right)) : Outcome{ false, songMissing() }; }
Outcome setCycle(bool on) { return S ? songOutcome(S->setCycle(H, on ? 1 : 0)) : Outcome{ false, songMissing() }; }

void watchLater(int ms, void (*fn)())
{
    if (!g_watch) g_watch = CreateThreadpoolTimer(watched, nullptr, nullptr);
    if (!g_watch) return;
    g_watchFn = fn;
    ULARGE_INTEGER due;
    due.QuadPart = (ULONGLONG)(-(LONGLONG)(ms < 1 ? 1 : ms) * 10000);
    FILETIME t{ due.LowPart, due.HighPart };
    SetThreadpoolTimer(g_watch, &t, 0, 0);
}

void stopWatch()
{
    g_watchFn = nullptr;
    if (!g_watch) return;
    SetThreadpoolTimer(g_watch, nullptr, 0, 0);
    WaitForThreadpoolTimerCallbacks(g_watch, TRUE);
    CloseThreadpoolTimer(g_watch);
    g_watch = nullptr;
}

} // namespace cunductor::host
