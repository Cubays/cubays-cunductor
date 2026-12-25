#include "task_wait.h"

#include <algorithm>

namespace cunductor::helper {
namespace {

constexpr DWORD kAskEveryMs = 400;

} // namespace

Asked askUntilOver(const Json& arguments, const Request& status, DWORD waitMs, HANDLE cancel)
{
    const ULONGLONG until = GetTickCount64() + waitMs;
    for (;;) {
        Asked asked = askChosen(arguments, status, cancel);
        // A Cubase that is busy for a moment does not end the wait.
        const bool again = asked.instance ? !asked.result["over"].boolOr(true) : asked.refusal.data["status"].str() == "not_answering";
        const ULONGLONG now = GetTickCount64();
        if (!again || now >= until) return asked;
        const DWORD pause = (DWORD)std::min<ULONGLONG>(kAskEveryMs, until - now);
        if (!cancel) Sleep(pause);
        else if (WaitForSingleObject(cancel, pause) == WAIT_OBJECT_0) return asked;
    }
}

} // namespace cunductor::helper
