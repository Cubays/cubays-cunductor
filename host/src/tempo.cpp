#include "cunductor/tempo.h"

#include <functional>
#include <limits>

#include "arrange_api.h"
#include "cunductor/song_service.h"
#include "global_api.h"
#include "internal.h"
#include "song_api.h"

namespace cunductor::host {

std::optional<Tempo> readTempo()
{
    CuGlbTempoInfo info{ sizeof info };
    if (!G || G->tempoInfo(&info) != CU_ARR_OK) return std::nullopt;
    Tempo t{ info.trackOn != 0, info.fixedBpm, {}, info.minBpm, info.maxBpm };
    for (const CuGlbTempoPoint& p : allOf(std::bind_front(G->tempoList, 0.0, std::numeric_limits<double>::max()), CuGlbTempoPoint{})) t.points.push_back({ p.ppq, p.bpm, p.ramp != 0 });
    if (t.points.empty()) return std::nullopt;
    return t;
}

Outcome writeTempo(double from, double to, const std::vector<TempoPoint>& points)
{
    std::vector<CuGlbTempoPoint> all;
    for (const TempoPoint& p : points) all.push_back({ p.at, p.bpm, p.ramp, 0 });
    return globalOutcome(G ? G->tempoReplace(H, from, to, all.data(), (int)all.size(), CU_GLB_AFTER_RAW, nullptr) : 0);
}

Outcome switchTempoTrack(bool on) { return globalOutcome(G ? G->setTempoTrack(H, on, nullptr) : 0); }

Outcome setFixedTempo(double bpm) { return S ? songOutcome(S->setTempo(H, bpm, nullptr)) : Outcome{ false, songMissing() }; }

std::optional<double> secondsAt(double ppq)
{
    CuArrPosition p{ sizeof p };
    if (!A || A->posAtPpq(ppq, &p) != CU_ARR_OK) return std::nullopt;
    return p.seconds;
}
std::optional<double> placeAt(double seconds)
{
    CuArrPosition p{ sizeof p };
    if (!A || !CU_SVC_HAS_FN(CuArrangeApi, A, posAtSeconds) || A->posAtSeconds(seconds, &p) != CU_ARR_OK) return std::nullopt;
    return p.ppq;
}

} // namespace cunductor::host
