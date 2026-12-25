#include "cunductor/markers.h"

#include <cubays/service_global.h>

#include <algorithm>

#include "internal.h"

namespace cunductor::host {

std::vector<Marker> readMarkers()
{
    const CuGlobalApi* g = H ? cuGetGlobalApi(H) : nullptr;
    if (!g || !CU_SVC_HAS_FN(CuGlobalApi, g, markerList)) return {};
    std::vector<CuSongMarker> all((size_t)std::max(0, g->markerList(nullptr, 0)));
    if (!all.empty()) all.resize((size_t)std::clamp(g->markerList(all.data(), (int)all.size()), 0, (int)all.size()));
    std::vector<Marker> out;
    for (const CuSongMarker& m : all)
        out.push_back({ m.nameUtf8, m.number, (m.flags & CU_SONG_MARKER_CYCLE) != 0, (m.flags & CU_SONG_MARKER_SELECTED) != 0, m.startPpq, m.endPpq });
    return out;
}

} // namespace cunductor::host
