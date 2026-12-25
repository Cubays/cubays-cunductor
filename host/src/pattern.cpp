// The only file that calls the core service cubays.exp.pattern.
#include "cunductor/pattern.h"

#include <cubays/service_pattern.h>

#include <algorithm>

#include "arrange_api.h"
#include "cunductor/song.h"
#include "internal.h"

namespace cunductor::host {
namespace {

const CuPatternApi* P = nullptr;

CuTrack handle(uint64_t track) { return (CuTrack)(uintptr_t)track; }

template <class Item, class Read>
std::vector<Item> readAll(Read read)
{
    const int count = read(nullptr, 0);
    if (count <= 0) return {};
    std::vector<Item> all((size_t)count);
    if constexpr (requires { all[0].structSize; })
        for (Item& i : all) i.structSize = sizeof(Item);
    all.resize((size_t)std::clamp(read(all.data(), count), 0, count));
    return all;
}

} // namespace

void startPatterns(const CuHost* h) { P = cuGetPatternApi(h); }
void stopPatterns() { P = nullptr; }

std::string patternsMissing()
{
    if (!A) return arrangeMissing();
    return P ? std::string() : "this Cubays core cannot read patterns in this Cubase version";
}

std::vector<PatternEvent> patternEventsOf(uint64_t track)
{
    std::vector<PatternEvent> out;
    if (!P || !track) return out;
    for (const CuPatEvent& e : readAll<CuPatEvent>([&](CuPatEvent* o, int cap) { return P->eventList(handle(track), o, cap); }))
        out.push_back({ e.startPpq, e.startPpq + e.lengthPpq, e.pattern, (e.flags & CU_PAT_EVENT_MUTED) != 0, (e.flags & CU_PAT_EVENT_SELECTED) != 0 });
    return out;
}

std::optional<Pattern> readPattern(uint64_t track, int pattern)
{
    CuPatTrack of{ sizeof of };
    CuPatInfo info{ sizeof info };
    if (!P || P->trackInfo(handle(track), &of) != CU_ARR_OK || P->patternInfo(handle(track), pattern, &info) != CU_ARR_OK) return std::nullopt;
    Pattern out{ info.nameUtf8, of.mode == CU_PAT_DRUM, info.steps, info.stepPpq, info.swing, (PatternWay)info.direction, {}, {} };
    for (const CuPatLane& l : readAll<CuPatLane>([&](CuPatLane* o, int cap) { return P->laneList(handle(track), pattern, o, cap); })) {
        PatternLane lane{ l.pitch, l.nameUtf8, l.steps, l.stepPpq, (l.flags & CU_PAT_LANE_FITS) != 0, l.swing, l.offsetPpq, (PatternWay)l.direction,
                          (l.flags & CU_PAT_LANE_MUTED) != 0, (l.flags & CU_PAT_LANE_SOLO) != 0, (l.flags & CU_PAT_LANE_SILENT) != 0, {} };
        if (l.sounding)
            for (const CuPatStep& s : readAll<CuPatStep>([&](CuPatStep* o, int cap) { return P->stepList(handle(track), pattern, (int32_t)out.lanes.size(), o, cap); }))
                lane.on.push_back({ s.step, s.length, s.velocity, s.repeats, s.velocityVariance, s.probability, s.gate, s.offsetPpq });
        out.lanes.push_back(std::move(lane));
    }
    for (const CuPatCurve& c : readAll<CuPatCurve>([&](CuPatCurve* o, int cap) { return P->curveList(handle(track), pattern, o, cap); }))
        out.curves.push_back({ c.nameUtf8, c.kind == CU_PAT_CC ? c.number : -1, c.lane, c.used });
    return out;
}

} // namespace cunductor::host
