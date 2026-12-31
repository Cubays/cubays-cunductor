// Cutting, glueing and repeating parts in the made-up Cubase.
#include <algorithm>
#include <set>
#include <tuple>
#include <utility>

#include "fake_state.h"

namespace cunductor::host {

std::pair<uint64_t, uint64_t> FakeCubase::splitPart(uint64_t id, double ppq)
{
    Track* on = nullptr;
    for (Track& t : tracks)
        if (t.parts.count(id)) on = &t;
    const Part whole = on->parts[id];
    Part left = whole, right = whole;
    left.end = right.start = ppq;
    left.same = right.same = 0;
    left.copies = right.copies = { Answer::No, 1 };
    left.notes.clear(), right.notes.clear();
    for (auto [n, note] : whole.notes) {
        const double end = note.start + note.length;
        if (note.start < ppq) left.notes[nextObject] = note, left.notes[nextObject++].length = std::min(end, ppq) - note.start;
        if (end > ppq + 1e-6) {
            note.start = std::max(note.start, ppq), note.length = end - note.start;
            right.notes[nextObject++] = note;
        }
    }
    std::erase_if(left.controllers, [&](const Controller& c) { return c.at >= ppq; });
    std::erase_if(right.controllers, [&](const Controller& c) { return c.at < ppq; });
    std::erase_if(left.directions, [&](const Direction& d) { return d.at >= ppq; });
    std::map<int, Direction> held;
    for (const Direction& d : whole.directions)
        if (d.at <= ppq && (!held.count(d.group) || d.at >= held[d.group].at)) held[d.group] = d;
    std::erase_if(right.directions, [&](const Direction& d) { return d.at <= ppq; });
    for (auto& [group, d] : held)
        if (!d.name.empty()) d.at = ppq, right.directions.push_back(d);
    const uint64_t before = nextObject++, after = nextObject++;
    on->parts.erase(id);
    on->parts[before] = std::move(left);
    on->parts[after] = std::move(right);
    return { before, after };
}

namespace {

decltype(CuArrangeApi::partCopy) copyOne = nullptr;

int partCut(const CuHost*, CuArrPartId id, double ppq, CuArrPartId* before, CuArrPartId* after)
{
    *before = *after = 0;
    return inEdit([&] {
        const auto* p = F->part(id);
        if (!p) return CU_ARR_GONE;
        if (p->locked) return CU_ARR_LOCKED;
        if (ppq < p->start + 1.0 / 480 || ppq > p->end - 1.0 / 480) return CU_ARR_OUT_OF_RANGE;
        std::tie(*before, *after) = F->splitPart(id, ppq);
        return CU_ARR_OK;
    });
}
int partsGlue(const CuHost*, const CuArrPartId* ids, int count, CuArrPartId* out)
{
    *out = 0;
    return inEdit([&]() -> int {
        if (count < 2 || std::set<uint64_t>(ids, ids + count).size() != (size_t)count) return CU_ARR_BAD_ARG;
        std::vector<const FakeCubase::Part*> all;
        FakeCubase::Track* track = nullptr;
        for (int i = 0; i < count; ++i) {
            const auto* p = F->part(ids[i]);
            if (!p) return CU_ARR_GONE;
            if (p->locked) return CU_ARR_LOCKED;
            for (auto& t : F->tracks)
                if (t.parts.count(ids[i]) && track != &t) {
                    if (i) return CU_ARR_WRONG_KIND;
                    track = &t;
                }
            all.push_back(p);
        }
        std::stable_sort(all.begin(), all.end(), [](const auto* a, const auto* b) { return a->start < b->start; });
        FakeCubase::Part whole = *all[0];
        whole.same = 0;
        whole.notes.clear();
        whole.controllers.clear();
        for (const auto* p : all) {
            whole.end = std::max(whole.end, p->end);
            for (const auto& c : p->controllers) whole.controllers.push_back(c);
            for (auto [n, note] : p->notes) {
                if (note.start < p->start || note.start >= p->end) continue;
                note.length = std::min(note.length, p->end - note.start);
                whole.notes[F->nextObject++] = note;
            }
        }
        for (int i = 0; i < count; ++i) track->parts.erase(ids[i]);
        track->parts[*out = F->nextObject++] = std::move(whole);
        return CU_ARR_OK;
    });
}
void share(uint64_t id, uint64_t copy)
{
    FakeCubase::Part &from = *F->part(id), &to = *F->part(copy);
    if (!from.same) from.same = F->nextObject++;
    to.same = from.same;
    to.notes = from.notes;
    for (auto& [n, note] : to.notes) note.start += to.start - from.start;
}
int partRepeat(const CuHost* h, CuArrPartId id, int times, double every, int shared, CuArrPartId* ids)
{
    const auto* from = F->part(id);
    if (!from) return inEdit([] { return CU_ARR_GONE; });
    if (every < 0) return inEdit([] { return CU_ARR_BAD_ARG; });
    const double start = from->start, by = every ? every : from->end - from->start;
    uint64_t on = 0;
    for (const auto& t : F->tracks)
        if (t.parts.count(id)) on = t.handle;
    for (int i = 0; i < times; ++i) {
        if (const int s = copyOne(h, id, handle(on), start + by * (i + 1), &ids[i])) return s;
        if (shared) share(id, ids[i]);
    }
    return CU_ARR_OK;
}
int partCopyShared(const CuHost* h, CuArrPartId id, CuTrack t, double start, CuArrPartId* out)
{
    const int s = copyOne(h, id, t, start, out);
    if (s == CU_ARR_OK) share(id, *out);
    return s;
}

} // namespace

void fakePieces(CuArrangeApi& a)
{
    copyOne = a.partCopy;
    a.partCut = partCut;
    a.partsGlue = partsGlue;
    a.partRepeat = partRepeat;
    a.partCopyShared = partCopyShared;
}

} // namespace cunductor::host
