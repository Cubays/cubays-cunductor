#include "cunductor/meters.h"

#include <cubays/service_meters.h>

#include <algorithm>

#include "cunductor/texts.h"
#include "internal.h"

namespace cunductor::host {
namespace {

const CuMetersApi* L = nullptr;
std::string g_missing = "Cunductor has not started";

Watched read(uint64_t channel)
{
    Watched w;
    w.channel = channel;
    CuMeterChannel c{ sizeof c };
    CuMeterOver overs[CU_METERS_MAX_OVERS];
    const int n = L->channel(H, channel, &c, overs, CU_METERS_MAX_OVERS);
    if (n < 0) return w;
    w.highest = CU_METERS_SILENCE_DB;
    for (int i = 0; i < std::min(c.sides, CU_METERS_MAX_SIDES); ++i) w.highest = std::max(w.highest, c.highest[i]);
    w.moved = w.highest > CU_METERS_SILENCE_DB;
    for (int i = 0; i < std::min(n, CU_METERS_MAX_OVERS); ++i)
        w.overs.push_back({ overs[i].fromPpq, overs[i].toPpq, overs[i].highest, overs[i].overs, !(overs[i].flags & CU_METERS_NOT_PLAYING) });
    w.dropped = std::max(0, c.stretches - (int)w.overs.size());
    CuMeterLevels now{ sizeof now };
    w.beforeFader = L->read(channel, &now) == CU_METERS_OK && now.position == CU_METERS_INPUT;
    return w;
}

} // namespace

void startMeters(const CuHost* h)
{
    L = cuGetMetersApi(h);
    g_missing.clear();
    if (!L) g_missing = "the Cubays core cannot read the meters in this Cubase version";
#define NEED(fn) \
    if (L && !CU_SVC_HAS_FN(CuMetersApi, L, fn)) { L = nullptr; g_missing = "the meter service of this Cubays core has no " #fn; }
    NEED(read)
    NEED(watch)
    NEED(result)
    NEED(watched)
    NEED(channel)
    NEED(stop)
#undef NEED
}
void stopMeters()
{
    if (L) L->stop(H);
    L = nullptr;
}

std::string metersMissing() { return g_missing; }

bool hasLevel(uint64_t channel)
{
    CuMeterLevels now{ sizeof now };
    return L && channel && L->read(channel, &now) == CU_METERS_OK;
}

Words watchLevels(const std::vector<uint64_t>& channels, double seconds)
{
    if (!L) return g_missing;
    static_assert(kMostWatchMinutes * 60 == CU_METERS_MAX_SECONDS);
    const std::vector<CuDeviceId> ids(channels.begin(), channels.end());
    const int n = ids.empty() ? CU_METERS_BAD_ARG : L->watch(H, ids.data(), (int)ids.size(), seconds);
    return n > 0 ? Words() : say("Cubase did not take it ({0})", n);
}
void endLevelWatch() { if (L) L->stop(H); }

LevelWatch readLevelWatch()
{
    LevelWatch out;
    CuMeterWatch w{ sizeof w };
    if (!L || L->result(H, &w) != CU_METERS_OK) return out;
    out.state = w.state == CU_METERS_RUNNING ? LevelWatch::State::Running : w.state == CU_METERS_TIME_OVER ? LevelWatch::State::TimeOver
              : w.state == CU_METERS_OTHER_PROJECT ? LevelWatch::State::OtherProject : LevelWatch::State::Stopped;
    out.seconds = w.seconds;
    std::vector<CuDeviceId> ids((size_t)std::max(0, L->watched(H, 0, nullptr, 0)));
    if (!ids.empty()) ids.resize((size_t)std::clamp(L->watched(H, 0, ids.data(), (int)ids.size()), 0, (int)ids.size()));
    for (const CuDeviceId id : ids) out.channels.push_back(read(id));
    return out;
}

} // namespace cunductor::host
