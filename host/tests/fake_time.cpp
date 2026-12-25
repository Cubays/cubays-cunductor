// cubays.exp.time over the parts, audio events and curves of the made-up Cubase. Its tempo and its signatures stay where they are.
#include <cubays/service_time.h>

#include "fake_state.h"

namespace cunductor::host {
namespace {

using Track = FakeCubase::Track;

constexpr double kEps = 1e-6, kEnd = 1e6;

// The whole song leaves a locked track as it is; one that is named refuses.
int reached(const CuTrack* tracks, int count, std::vector<uint64_t>& out)
{
    for (const Track& t : F->tracks)
        if (!count && !t.locked) out.push_back(t.handle);
    for (int i = 0; i < count; ++i) {
        const Track* t = F->track(of(tracks[i]));
        if (!t) return CU_ARR_GONE;
        if (t->locked) return F->refusedAt = i, CU_ARR_LOCKED;
        for (const Track& in : F->tracks)
            if (in.handle == t->handle || in.folder == t->handle) out.push_back(in.handle);
    }
    return CU_ARR_OK;
}

template <class Thing>
void moveOne(Thing& p, double by)
{
    p.start += by, p.end += by;
}
void shift(FakeCubase::Part& p, double by)
{
    moveOne(p, by);
    for (auto& [n, note] : p.notes) note.start += by;
    for (auto& c : p.controllers) c.at += by;
}
void shift(FakeCubase::Audio& a, double by)
{
    moveOne(a, by);
    for (auto& [n, in] : a.inside) moveOne(in, by);
}

void cutAt(uint64_t track, double at)
{
    const auto across = [&](const auto& all) {
        for (const auto& [id, p] : all)
            if (p.start < at - kEps && p.end > at + kEps) return id;
        return uint64_t(0);
    };
    while (const uint64_t id = across(F->track(track)->parts)) F->splitPart(id, at);
    while (const uint64_t id = across(F->track(track)->audio)) F->split(id, at);
}
void behind(uint64_t track, double from, double by)
{
    for (auto& [id, p] : F->track(track)->parts)
        if (p.start >= from - kEps) shift(p, by);
    for (auto& [id, a] : F->track(track)->audio)
        if (a.start >= from - kEps) shift(a, by);
}

// The curves go with the time, also those of a locked track. At an edge there are two points, with what was on either side.
using Points = std::vector<FakeCubase::Point>;
Points piece(const FakeCubase::Curve& c, double from, double to)
{
    Points out{ { from, curveAt(c, from) } };
    for (const FakeCubase::Point& p : c.points)
        if (p.at > from + kEps && p.at < to - kEps) out.push_back(p);
    out.push_back({ to, curveAt(c, to - kEps) });
    return out;
}
void add(Points& to, const Points& more, double by)
{
    for (FakeCubase::Point p : more) p.at += by, to.push_back(p);
}
template <class Do>
void eachCurve(const std::vector<uint64_t>& tracks, bool whole, Do&& change)
{
    for (Track& t : F->tracks)
        if (whole || std::find(tracks.begin(), tracks.end(), t.handle) != tracks.end())
            for (FakeCubase::Curve& c : t.curves)
                if (!c.points.empty()) change(c);
}
void curvesInsert(FakeCubase::Curve& c, double at, double length)
{
    Points now = piece(c, 0, at);
    add(now, { { at, curveAt(c, at) } }, 0);
    add(now, piece(c, at, kEnd), length);
    c.points = std::move(now);
}
void curvesRemove(FakeCubase::Curve& c, double from, double to)
{
    Points now = piece(c, 0, from);
    add(now, piece(c, to, kEnd), from - to);
    c.points = std::move(now);
}
void curvesLay(FakeCubase::Curve& c, const Points& taken, double by)
{
    Points now = piece(c, 0, taken.front().at + by);
    add(now, taken, by);
    add(now, piece(c, taken.back().at + by, kEnd), 0);
    c.points = std::move(now);
}

bool isAnything(const std::vector<uint64_t>& tracks, double from, double to = 1e12)
{
    const auto in = [&](const auto& one) { return one.second.end > from + kEps && one.second.start < to - kEps; };
    return std::any_of(tracks.begin(), tracks.end(), [&](uint64_t t) { return std::any_of(F->track(t)->parts.begin(), F->track(t)->parts.end(), in) || std::any_of(F->track(t)->audio.begin(), F->track(t)->audio.end(), in); });
}

int insert(double at, double length, const std::vector<uint64_t>& tracks)
{
    if (at < 0 || length <= 0 || at > projectLength() + kEps) return CU_ARR_OUT_OF_RANGE;
    for (const uint64_t t : tracks) cutAt(t, at), behind(t, at, length);
    double end = 0;
    for (const uint64_t t : tracks) {
        for (const auto& [id, p] : F->track(t)->parts) end = std::max(end, p.end);
        for (const auto& [id, a] : F->track(t)->audio) end = std::max(end, a.end);
    }
    while (projectLength() < end - kEps) ++F->bars;
    return CU_ARR_OK;
}

int timeInsert(const CuHost*, double at, double length, const CuTrack* tracks, int count)
{
    return inEdit([&] {
        std::vector<uint64_t> all;
        const int s = reached(tracks, count, all);
        F->nothingEdited = !s && !isAnything(all, at);
        if (!s) eachCurve(all, !count, [&](FakeCubase::Curve& c) { curvesInsert(c, at, length); });
        return s ? s : insert(at, length, all);
    });
}
int timeRemove(const CuHost*, double from, double to, const CuTrack* tracks, int count)
{
    return inEdit([&]() -> int {
        std::vector<uint64_t> all;
        if (const int s = reached(tracks, count, all)) return s;
        if (from < 0 || to <= from || to > projectLength() + kEps) return CU_ARR_OUT_OF_RANGE;
        F->nothingEdited = !isAnything(all, from);
        const auto inside = [&](const auto& one) { return one.second.start >= from - kEps && one.second.end <= to + kEps; };
        for (const uint64_t t : all) {
            cutAt(t, from), cutAt(t, to);
            std::erase_if(F->track(t)->parts, inside);
            std::erase_if(F->track(t)->audio, inside);
            behind(t, to, from - to);
        }
        eachCurve(all, !count, [&](FakeCubase::Curve& c) { curvesRemove(c, from, to); });
        return CU_ARR_OK;
    });
}
template <class Thing>
std::vector<Thing> pieces(const std::map<uint64_t, Thing>& all, double from, double to)
{
    std::vector<Thing> out;
    for (const auto& [id, p] : all)
        if (p.start >= from - kEps && p.end <= to + kEps) out.push_back(p);
    return out;
}
int timeCopy(const CuHost*, double from, double to, double at, int how, const CuTrack* tracks, int count)
{
    return inEdit([&]() -> int {
        std::vector<uint64_t> all;
        if (const int s = reached(tracks, count, all)) return s;
        if (from < 0 || to <= from || to > projectLength() + kEps) return CU_ARR_OUT_OF_RANGE;
        F->nothingEdited = !isAnything(all, from, to) && (how != CU_TIME_INSERT || !isAnything(all, at));
        const std::vector<Track> was = F->tracks;
        std::map<uint64_t, std::pair<std::vector<FakeCubase::Part>, std::vector<FakeCubase::Audio>>> taken;
        for (const uint64_t t : all) {
            cutAt(t, from), cutAt(t, to);
            taken[t] = { pieces(F->track(t)->parts, from, to), pieces(F->track(t)->audio, from, to) };
        }
        F->tracks = was;                    // the source itself is not cut
        eachCurve(all, !count, [&](FakeCubase::Curve& c) {
            const Points stretch = piece(c, from, to);
            if (how == CU_TIME_INSERT) curvesInsert(c, at, to - from);
            curvesLay(c, stretch, at - from);
        });
        if (how == CU_TIME_INSERT)
            if (const int s = insert(at, to - from, all)) return s;
        for (auto& [t, things] : taken) {
            for (FakeCubase::Part& p : things.first) {
                shift(p, at - from);
                FakeCubase::Part copy = p;
                copy.notes.clear();
                for (const auto& [n, note] : p.notes) copy.notes[F->nextObject++] = note;
                F->track(t)->parts[F->nextObject++] = std::move(copy);
            }
            for (FakeCubase::Audio& a : things.second) {
                shift(a, at - from);
                a.before = a.after = 0;
                F->track(t)->audio[F->nextObject++] = std::move(a);
            }
        }
        return CU_ARR_OK;
    });
}

} // namespace

void fakeTime(CuTimeApi& time)
{
    time = { CU_TIME_API_VERSION, sizeof time };
    time.timeInsert = timeInsert;
    time.timeRemove = timeRemove;
    time.timeCopy = timeCopy;
}

} // namespace cunductor::host
