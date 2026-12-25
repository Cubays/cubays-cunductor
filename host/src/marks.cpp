#include "cunductor/marks.h"

#include <cubays/service_marks.h>

#include "internal.h"
#include "part_numbers.h"

namespace cunductor::host {

bool mark(const Marked& marked)
{
    const CuMarksApi* api = H ? cuGetMarksApi(H) : nullptr;
    if (!api) return false;
    std::vector<CuTrack> tracks;
    std::vector<uint64_t> events;
    for (const uint64_t t : marked.tracks) tracks.push_back((CuTrack)(uintptr_t)t);
    for (const uint64_t p : marked.parts) events.push_back(partNow(p));
    for (const uint64_t e : marked.events) events.push_back(eventNow(e));
    const bool rows = CU_SVC_HAS_FN(CuMarksApi, api, tracks) && api->tracks(H, tracks.data(), (int)tracks.size(), CU_MARKS_REPLACE) >= 0;
    const bool parts = CU_SVC_HAS_FN(CuMarksApi, api, events) && api->events(H, events.data(), (int)events.size(), CU_MARKS_REPLACE) >= 0;
    return rows || parts;
}

} // namespace cunductor::host
