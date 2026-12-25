#include "cunductor/marker_write.h"

#include "global_api.h"
#include "internal.h"

namespace cunductor::host {
namespace {

CuSongMarker markerOf(const Marker& m)
{
    CuSongMarker c{ m.start, m.end, m.number, m.cycle ? (uint32_t)CU_SONG_MARKER_CYCLE : 0u };
    putName(m.name, c.nameUtf8);
    return c;
}

} // namespace

Outcome addMarker(Marker& marker)
{
    const CuSongMarker m = markerOf(marker);
    int32_t number = marker.number;
    const Outcome o = globalOutcome(G ? G->markerAdd(H, &m, &number) : 0);
    if (o.ok) marker.number = number;
    return o;
}

Outcome changeMarker(const Marker& now, const Marker& to)
{
    const CuSongMarker which = markerOf(now), wanted = markerOf(to);
    return globalOutcome(G ? G->markerChange(H, &which, &wanted) : 0);
}

Outcome deleteMarker(const Marker& now)
{
    const CuSongMarker which = markerOf(now);
    return globalOutcome(G ? G->markerDelete(H, &which) : 0);
}

} // namespace cunductor::host
