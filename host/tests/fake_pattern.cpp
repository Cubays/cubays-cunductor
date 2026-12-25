// The core's pattern service over the made-up Cubase.
#include <algorithm>

#include "fake_state.h"

namespace cunductor::host {
namespace {

template <size_t N> void text(char (&to)[N], const std::string& s) { snprintf(to, N, "%s", s.c_str()); }
template <class T>
int give(const std::vector<T>& all, T* out, int cap)
{
    for (int i = 0; out && i < cap && i < (int)all.size(); ++i) out[i] = all[(size_t)i];
    return (int)all.size();
}

int wrong(CuTrack t)
{
    const auto* track = F->track(of(t));
    if (!track) return CU_ARR_GONE;
    return track->type == CU_TRACK_MIDI || track->type == CU_TRACK_INSTRUMENT || track->stack ? CU_ARR_OK : CU_ARR_WRONG_KIND;
}
int wrong(CuTrack t, int32_t pattern)
{
    if (const int s = wrong(t)) return s;
    return pattern >= 0 && pattern < (int32_t)F->track(of(t))->patterns.size() ? CU_ARR_OK : CU_ARR_OUT_OF_RANGE;
}
const Pattern& patternOf(CuTrack t, int32_t pattern) { return F->track(of(t))->patterns[(size_t)pattern]; }

int eventList(CuTrack t, CuPatEvent* out, int cap)
{
    if (const int s = wrong(t)) return s;
    std::vector<CuPatEvent> all;
    for (const PatternEvent& e : F->track(of(t))->patternEvents)
        all.push_back({ F->nextObject++, e.start, e.end - e.start, e.pattern, (e.muted ? CU_PAT_EVENT_MUTED : 0u) | (e.selected ? CU_PAT_EVENT_SELECTED : 0u) });
    std::stable_sort(all.begin(), all.end(), [](const CuPatEvent& a, const CuPatEvent& b) { return a.startPpq < b.startPpq; });
    return give(all, out, cap);
}
int trackInfo(CuTrack t, CuPatTrack* out)
{
    if (const int s = wrong(t)) return s;
    const auto& patterns = F->track(of(t))->patterns;
    *out = { sizeof *out, patterns.empty() || patterns[0].drum ? CU_PAT_DRUM : CU_PAT_MELODIC, (int32_t)patterns.size(), 0 };
    return CU_ARR_OK;
}
int patternInfo(CuTrack t, int32_t pattern, CuPatInfo* out)
{
    if (const int s = wrong(t, pattern)) return s;
    const Pattern& p = patternOf(t, pattern);
    *out = { sizeof *out, p.steps, p.step, p.swing, (int32_t)p.way, (int32_t)p.lanes.size(), (int32_t)p.curves.size() };
    text(out->nameUtf8, p.name);
    return CU_ARR_OK;
}
int laneList(CuTrack t, int32_t pattern, CuPatLane* out, int cap)
{
    if (const int s = wrong(t, pattern)) return s;
    std::vector<CuPatLane> all;
    for (const PatternLane& l : patternOf(t, pattern).lanes) {
        all.push_back({ sizeof(CuPatLane), (l.muted ? CU_PAT_LANE_MUTED : 0u) | (l.solo ? CU_PAT_LANE_SOLO : 0u) | (l.silent ? CU_PAT_LANE_SILENT : 0u) | (l.fits ? CU_PAT_LANE_FITS : 0u),
                        l.pitch, l.steps, l.step, l.swing, l.offset, (int32_t)l.way, (int32_t)l.on.size() });
        text(all.back().nameUtf8, l.name);
    }
    return give(all, out, cap);
}
int stepList(CuTrack t, int32_t pattern, int32_t lane, CuPatStep* out, int cap)
{
    if (const int s = wrong(t, pattern)) return s;
    const Pattern& p = patternOf(t, pattern);
    if (lane < 0 || lane >= (int32_t)p.lanes.size()) return CU_ARR_OUT_OF_RANGE;
    std::vector<CuPatStep> all;
    for (const PatternStep& s : p.lanes[(size_t)lane].on) all.push_back({ s.step, s.length, s.velocity, s.repeats, s.variance, s.probability, s.gate, s.offset });
    return give(all, out, cap);
}
int curveList(CuTrack t, int32_t pattern, CuPatCurve* out, int cap)
{
    if (const int s = wrong(t, pattern)) return s;
    std::vector<CuPatCurve> all;
    for (const PatternCurve& c : patternOf(t, pattern).curves) {
        all.push_back({ sizeof(CuPatCurve), c.controller < 0 ? CU_PAT_AUTOMATION : CU_PAT_CC, std::max(c.controller, 0), c.lane, 16, c.used });
        text(all.back().nameUtf8, c.name);
    }
    return give(all, out, cap);
}

} // namespace

void fakePatterns(CuPatternApi& p)
{
    p = { CU_PATTERN_API_VERSION, sizeof p, 0, 0, eventList, trackInfo, patternInfo, laneList, stepList, curveList };
}

} // namespace cunductor::host
