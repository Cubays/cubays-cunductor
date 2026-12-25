// The mod's timers for later work, and whether Cubase is in the middle of something. Cubays has no timer: a thread of Windows' pool posts.
#include <windows.h>

#include <atomic>

#include "cunductor/texts.h"
#include "arrange_api.h"
#include "cunductor/host.h"
#include "cunductor/mixdown.h"
#include "cunductor/song_jobs.h"
#include "internal.h"

namespace cunductor::host {
namespace {

struct Later {
    PTP_TIMER timer = nullptr;
    std::atomic<void (*)()> fn{ nullptr };

    void call(int ms, void (*f)())
    {
        if (!timer) return;
        fn = f;
        ULARGE_INTEGER due;
        due.QuadPart = (ULONGLONG)(-(LONGLONG)(ms < 1 ? 1 : ms) * 10000);
        FILETIME t{ due.LowPart, due.HighPart };
        SetThreadpoolTimer(timer, &t, 0, 0);
    }
} g_later, g_idle, g_hearing;

void CALLBACK fired(PTP_CALLBACK_INSTANCE, void* later, PTP_TIMER)
{
    postToUi([](void* l) { if (auto fn = ((Later*)l)->fn.exchange(nullptr)) fn(); }, later);
}

// A dialog switches off the window it belongs to.
BOOL CALLBACK switchedOff(HWND h, LPARAM out)
{
    if (!IsWindowVisible(h) || IsWindowEnabled(h) || !(GetWindowLongW(h, GWL_STYLE) & WS_SYSMENU)) return TRUE;
    *(bool*)out = true;
    return FALSE;
}

} // namespace

bool startTimer()
{
    for (Later* l : { &g_later, &g_idle, &g_hearing }) l->timer = CreateThreadpoolTimer(fired, l, nullptr);
    return g_later.timer && g_idle.timer && g_hearing.timer;
}

void stopTimer()
{
    for (Later* l : { &g_later, &g_idle, &g_hearing }) {
        l->fn = nullptr;
        if (!l->timer) continue;
        SetThreadpoolTimer(l->timer, nullptr, 0, 0);
        WaitForThreadpoolTimerCallbacks(l->timer, TRUE);
        CloseThreadpoolTimer(l->timer);
        l->timer = nullptr;
    }
}

void callLater(int ms, void (*fn)()) { g_later.call(ms, fn); }
void callIdle(int ms, void (*fn)()) { g_idle.call(ms, fn); }
void callHearing(int ms, void (*fn)()) { g_hearing.call(ms, fn); }

Words notNow()
{
    if (ownSongJobRuns() || ownMixdownRuns()) return {};     // the progress window of our own render or export
    GUITHREADINFO g{ sizeof g };
    if (GetGUIThreadInfo(GetCurrentThreadId(), &g)) {
        if (g.flags & (GUI_INMENUMODE | GUI_POPUPMENUMODE | GUI_SYSTEMMENUMODE)) return say("a menu is open in Cubase");
        if (g.hwndCapture || (g.flags & GUI_INMOVESIZE)) return say("the mouse button is held down in Cubase");
    }
    bool dialog = false;
    EnumThreadWindows(GetCurrentThreadId(), switchedOff, (LPARAM)&dialog);
    if (dialog) return say("a dialog is open in Cubase");
    return A && A->canEdit(H, 0) == CU_ARR_BUSY ? say("a menu or a list is open in Cubase") : Words();
}

} // namespace cunductor::host
