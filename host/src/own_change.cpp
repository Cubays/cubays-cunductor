#include "cunductor/own_change.h"

#include <cubays/service_mixer_history.h>

#include <algorithm>
#include <deque>
#include <optional>

#include "cunductor/parameter.h"
#include "cunductor/what_changed.h"
#include "internal.h"

namespace cunductor::host {
namespace {

constexpr int kDay = 24 * 60 * 60;
constexpr size_t kMost = 1000;

struct Span {
    int began, ended;
    bool has(int second) const { return (second - began + kDay + 1) % kDay - 1 <= (ended - began + kDay) % kDay + kHistoryGraceSeconds; }
};
std::deque<Span> g_wrote;               // the newest last

std::optional<int> g_roundStart;

void remember(int began, int now)
{
    if (!g_wrote.empty() && g_wrote.back().has(began)) g_wrote.back().ended = now;
    else g_wrote.push_back({ began, now });
    if (g_wrote.size() > kMost) g_wrote.pop_front();
}

} // namespace

void editingRound(bool active)
{
    if (active == g_roundStart.has_value()) return;
    if (active) g_roundStart = secondNow();
    else {
        remember(*g_roundStart, secondNow());
        g_roundStart.reset();
    }
}

OwnChange::OwnChange() : began_(secondNow()) { resetMergeWindow(); }

OwnChange::~OwnChange()
{
    if (dropped_) return;
    // Cubase makes one row of what moves the same value within ten seconds: his next move there gets a row of its own.
    const CuMixerHistoryApi* api = cuGetMixerHistoryApi(H);
    if (api && CU_SVC_HAS_FN(CuMixerHistoryApi, api, keepApart)) api->keepApart();
    if (!g_roundStart) remember(began_, secondNow());
}

bool wroteAround(int second)
{
    if (g_roundStart && Span{ *g_roundStart, secondNow() }.has(second)) return true;
    return std::any_of(g_wrote.begin(), g_wrote.end(), [&](const Span& s) { return s.has(second); });
}

} // namespace cunductor::host
