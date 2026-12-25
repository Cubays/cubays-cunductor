// The core's expression service over the made-up Cubase: a line comes back as many points, a direction ends a tick before its part.
#include <algorithm>
#include <cmath>

#include "fake_state.h"

namespace cunductor::host {
namespace {

constexpr double kTick = 1.0 / 480, kNear = 1e-4;
constexpr double kStep = 0.02;              // between the points of a line, quarter notes

using Part = FakeCubase::Part;
using Note = FakeCubase::Note;

template <class T>
int give(const std::vector<T>& all, T* out, int cap)
{
    for (int i = 0; out && i < cap && i < (int)all.size(); ++i) out[i] = all[(size_t)i];
    return (int)all.size();
}
template <size_t N> void text(char (&to)[N], const std::string& s) { snprintf(to, N, "%s", s.c_str()); }

FakeCubase::Track* trackWith(uint64_t part)
{
    for (auto& t : F->tracks)
        if (t.parts.count(part)) return &t;
    return nullptr;
}
bool holds(const FakeCubase::Track& t) { return t.type == CU_TRACK_MIDI || t.type == CU_TRACK_INSTRUMENT; }
const FakeCubase::ExpressionMap* mapCalled(const std::string& name)
{
    for (const auto& m : F->maps)
        if (m.name == name) return &m;
    return nullptr;
}
CuExprMap told(const FakeCubase::ExpressionMap& m)
{
    CuExprMap out{ sizeof out, (int32_t)m.articulations.size(), (int32_t)m.articulations.size() };
    text(out.nameUtf8, m.name);
    return out;
}
int numberOf(const FakeCubase::ExpressionMap& m, const std::string& name, bool direction)
{
    for (size_t i = 0; i < m.articulations.size(); ++i)
        if (m.articulations[i].name == name && m.articulations[i].direction == direction) return (int)i;
    return -1;
}

int expressionList(CuTrack track, CuExprInfo* out, int cap)
{
    const auto* t = F->track(of(track));
    if (!t || !holds(*t)) return t ? CU_ARR_WRONG_KIND : CU_ARR_GONE;
    std::vector<CuExprInfo> all;
    if (F->device(t->handle))
        for (const auto& o : F->offered) {
            CuExprInfo i{ sizeof i, o.flags, { CU_EXPR_VST3, o.number }, 0.5, o.steps };
            text(i.nameUtf8, o.name), text(i.unitUtf8, o.unit);
            all.push_back(i);
        }
    return give(all, out, cap);
}

// The note, or a status.
int noteOf(CuArrPartId part, CuArrNoteId note, Note*& out)
{
    Part* p = F->part(part);
    if (!p || !p->notes.count(note)) return CU_ARR_GONE;
    out = &p->notes[note];
    return CU_ARR_OK;
}
int noteInfo(CuArrPartId part, CuArrNoteId note, CuExprNote* out)
{
    Note* n = nullptr;
    if (const int s = noteOf(part, note, n)) return s;
    out->expressions = (int)n->curves.size();
    out->lengthPpq = n->length;
    out->releasePpq = n->release;
    return CU_ARR_OK;
}
int curveList(CuArrPartId part, CuArrNoteId note, CuExprUsed* out, int cap)
{
    Note* n = nullptr;
    if (const int s = noteOf(part, note, n)) return s;
    std::vector<CuExprUsed> all;
    for (const auto& [key, points] : n->curves) all.push_back({ { key.first, key.second }, (int)points.size(), points.size() == 1 && points[0].first == 0 });
    return give(all, out, cap);
}
int curveGet(CuArrPartId part, CuArrNoteId note, const CuExprKey* key, CuExprPoint* out, int cap)
{
    Note* n = nullptr;
    if (const int s = noteOf(part, note, n)) return s;
    std::vector<CuExprPoint> all;
    if (const auto c = n->curves.find({ key->kind, key->number }); c != n->curves.end())
        for (const auto& [at, value] : c->second) all.push_back({ at, value, 0, 0 });
    return give(all, out, cap);
}

int mapList(CuExprMap* out, int cap)
{
    std::vector<CuExprMap> all;
    for (const auto& m : F->maps) all.push_back(told(m));
    return give(all, out, cap);
}
int mapOfTrack(CuTrack track, CuExprMap* out)
{
    const auto* t = F->track(of(track));
    if (!t || !holds(*t)) return t ? CU_ARR_WRONG_KIND : CU_ARR_GONE;
    const auto* m = mapCalled(t->map);
    if (!m) return CU_EXPR_NO_MAP;
    *out = told(*m);
    return CU_ARR_OK;
}
int articulationList(const char* map, CuExprArticulation* out, int cap)
{
    const auto* m = mapCalled(map);
    if (!m) return CU_EXPR_NO_MAP;
    std::vector<CuExprArticulation> all;
    for (const auto& a : m->articulations) {
        CuExprArticulation i{ sizeof i, (int32_t)all.size(), a.group, a.direction };
        text(i.nameUtf8, a.name), text(i.textUtf8, a.text), text(i.groupUtf8, a.groupName);
        all.push_back(i);
    }
    return give(all, out, cap);
}
int slotList(const char* map, CuExprSlot* out, int cap)
{
    const auto* m = mapCalled(map);
    if (!m) return CU_EXPR_NO_MAP;
    std::vector<CuExprSlot> all;
    for (const auto& a : m->articulations) {
        CuExprSlot s{ sizeof s, (int32_t)all.size() };
        s.remoteKey = m->keys + (int)all.size();
        s.articulationCount = 1;
        s.articulations[0] = (int32_t)all.size();
        s.channel = -1;
        s.messageCount = 1;
        s.messages[0] = { 0x90, (uint8_t)s.remoteKey, 100, 0 };
        text(s.nameUtf8, a.name);
        all.push_back(s);
    }
    return give(all, out, cap);
}
int noteArticulations(CuArrPartId part, CuArrNoteId note, int32_t* out, int cap)
{
    Note* n = nullptr;
    if (const int s = noteOf(part, note, n)) return s;
    const auto* m = mapCalled(trackWith(part)->map);
    if (!m) return CU_EXPR_NO_MAP;
    std::vector<int32_t> all;
    for (const std::string& name : n->marks)
        if (const int i = numberOf(*m, name, false); i >= 0) all.push_back(i);
    return give(all, out, cap);
}
int directionList(CuArrPartId part, CuExprDirection* out, int cap)
{
    const Part* p = F->part(part);
    if (!p) return CU_ARR_GONE;
    const auto* m = mapCalled(trackWith(part)->map);
    if (!m) return CU_EXPR_NO_MAP;
    std::vector<CuExprDirection> all;
    for (const auto& d : p->directions)
        if (const int i = d.name.empty() ? -1 : numberOf(*m, d.name, true); d.name.empty() || i >= 0) all.push_back({ d.at, i, d.group });
    std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.ppq < b.ppq; });
    return give(all, out, cap);
}

int onNote(CuArrPartId part, CuArrNoteId note, const std::function<int(Note&)>& what)
{
    return inEdit([&]() -> int {
        Note* n = nullptr;
        if (const int s = noteOf(part, note, n)) return s;
        return F->part(part)->locked ? CU_ARR_LOCKED : what(*n);
    });
}
int curveSet(const CuHost*, CuArrPartId part, CuArrNoteId note, const CuExprKey* key, const CuExprPoint* points, int count)
{
    return onNote(part, note, [&](Note& n) -> int {
        std::vector<std::pair<double, double>> all;
        for (int i = 0; i < count; ++i) {
            const CuExprPoint& p = points[i];
            if (p.ppq < -1e-6 || p.ppq > n.length + n.release + 1e-4 || p.value < 0 || p.value > 1) return CU_ARR_OUT_OF_RANGE;
            all.push_back({ p.ppq, p.value });
            if (!(p.flags & CU_EXPR_POINT_RAMP) || i + 1 == count) continue;
            for (double at = p.ppq + kStep; at < points[i + 1].ppq - kStep / 2; at += kStep) all.push_back({ at, p.value + (points[i + 1].value - p.value) * (at - p.ppq) / (points[i + 1].ppq - p.ppq) });
        }
        if (all.empty()) n.curves.erase({ key->kind, key->number });
        else n.curves[{ key->kind, key->number }] = std::move(all);
        return CU_ARR_OK;
    });
}
int curvesDelete(const CuHost*, CuArrPartId part, CuArrNoteId note)
{
    return onNote(part, note, [](Note& n) { return n.curves.clear(), (int)CU_ARR_OK; });
}
int releaseSet(const CuHost*, CuArrPartId part, CuArrNoteId note, double release)
{
    return onNote(part, note, [&](Note& n) { return n.release = release, (int)CU_ARR_OK; });
}

int mapLoad(const CuHost*, const char* path, CuExprMap* out)
{
    return inEdit([&]() -> int {
        const auto f = F->mapFiles.find(path);
        if (f == F->mapFiles.end()) return CU_EXPR_NOT_A_MAP;
        if (!mapCalled(f->second.name)) F->maps.push_back(f->second);
        *out = told(f->second);
        return CU_ARR_OK;
    });
}
int mapSet(const CuHost*, CuTrack track, const char* map)
{
    return inEdit([&]() -> int {
        auto* t = F->track(of(track));
        if (!t || !holds(*t)) return t ? CU_ARR_WRONG_KIND : CU_ARR_GONE;
        if (t->locked) return CU_ARR_LOCKED;
        if (map && !mapCalled(map)) return CU_EXPR_NO_MAP;
        t->map = map ? map : "";
        return CU_ARR_OK;
    });
}

// The part and the map of its track, for an edit.
int target(CuArrPartId part, Part*& p, const FakeCubase::ExpressionMap*& m)
{
    p = F->part(part);
    if (!p) return CU_ARR_GONE;
    if (p->locked) return CU_ARR_LOCKED;
    m = mapCalled(trackWith(part)->map);
    return m ? CU_ARR_OK : CU_EXPR_NO_MAP;
}
int marks(CuArrPartId part, const CuArrNoteId* notes, int count, int32_t number, int32_t group)      // number -1: only away with those of the group
{
    return inEdit([&]() -> int {
        Part* p = nullptr;
        const FakeCubase::ExpressionMap* m = nullptr;
        if (const int s = target(part, p, m)) return s;
        if (number >= (int)m->articulations.size()) return CU_ARR_OUT_OF_RANGE;
        if (number >= 0 && m->articulations[(size_t)number].direction) return CU_EXPR_OTHER_SORT;
        if (number >= 0) group = m->articulations[(size_t)number].group;
        for (int i = 0; i < count; ++i) {
            if (!p->notes.count(notes[i])) return CU_ARR_GONE;
            std::set<std::string>& has = p->notes[notes[i]].marks;
            for (const auto& a : m->articulations)
                if (!a.direction && (group < 0 || a.group == group)) has.erase(a.name);
            if (number >= 0) has.insert(m->articulations[(size_t)number].name);
        }
        return CU_ARR_OK;
    });
}
int articulationSet(const CuHost*, CuArrPartId part, const CuArrNoteId* notes, int count, int32_t number) { return marks(part, notes, count, number, -1); }
int articulationClear(const CuHost*, CuArrPartId part, const CuArrNoteId* notes, int count, int32_t group) { return marks(part, notes, count, -1, group); }

int direction(CuArrPartId part, int32_t number, int32_t group, double from, double to)
{
    return inEdit([&]() -> int {
        Part* p = nullptr;
        const FakeCubase::ExpressionMap* m = nullptr;
        if (const int s = target(part, p, m)) return s;
        if (number >= 0 && !m->articulations.at((size_t)number).direction) return CU_EXPR_OTHER_SORT;
        if (number >= 0) group = m->articulations[(size_t)number].group;
        if (to <= from || from < p->start - 1e-6 || to > p->end + 1e-6) return CU_ARR_OUT_OF_RANGE;
        to = std::min(to, p->end - kTick);
        const std::string name = number >= 0 ? m->articulations[(size_t)number].name : "";
        const auto in = [&](double at) { return at >= from - kNear && at < to - kNear; };
        // The other parts count too, muted ones do not; of two at one position the one in the part further behind.
        std::vector<const FakeCubase::Part*> all;
        for (const auto& [id, other] : trackWith(part)->parts)
            if (&other == p || !other.muted) all.push_back(&other);
        std::stable_sort(all.begin(), all.end(), [](const auto* a, const auto* b) { return a->start < b->start; });
        const auto holding = [&](double at, bool with) {
            const FakeCubase::Direction* last = nullptr;
            for (const FakeCubase::Part* one : all)
                for (const auto& d : one->directions)
                    if (d.group == group && (with || one != p ? d.at <= at + kNear : d.at < at - kNear) && (!last || d.at >= last->at - kNear)) last = &d;
            return last ? last->name : std::string();
        };
        const std::string before = holding(from, false), after = holding(to, true);
        std::vector<double> at;
        if (before != name) at.push_back(from);
        bool behind = false;
        for (const FakeCubase::Part* one : all) {
            behind |= one == p;
            for (const auto& d : one->directions)
                if (one != p && d.group == group && d.name != name && in(d.at)) {
                    if (behind) return CU_ARR_FAILED;
                    if (std::none_of(at.begin(), at.end(), [&](double x) { return std::fabs(x - d.at) <= kNear; })) at.push_back(d.at);
                }
        }
        const bool atEnd = std::any_of(p->directions.begin(), p->directions.end(), [&](const auto& d) { return d.group == group && std::fabs(d.at - to) <= kNear; });
        std::erase_if(p->directions, [&](const auto& d) { return d.group == group && in(d.at); });
        for (const double x : at) p->directions.push_back({ x, name, group });
        if (!atEnd && after != name) p->directions.push_back({ to, after, group });
        return CU_ARR_OK;
    });
}
int directionSet(const CuHost*, CuArrPartId part, int32_t number, double from, double to) { return direction(part, number, -1, from, to); }
int directionClear(const CuHost*, CuArrPartId part, int32_t group, double from, double to) { return direction(part, -1, group, from, to); }

} // namespace

std::string printed(const FakeCubase::Note& n)
{
    std::string all;
    for (const auto& [key, points] : n.curves)
        for (const auto& [at, value] : points) all += ' ' + std::to_string(key.first) + '/' + std::to_string(key.second) + ' ' + std::to_string(at) + ' ' + std::to_string(value);
    for (const std::string& m : n.marks) all += ' ' + m;
    return all;
}

void fakeExpression(CuExpressionApi& e)
{
    e = { CU_EXPRESSION_API_VERSION, sizeof e, 0, 0, expressionList, noteInfo, curveList, curveGet, mapList, mapOfTrack, articulationList, slotList, noteArticulations, directionList,
          curveSet, curvesDelete, releaseSet, mapLoad, mapSet, articulationSet, articulationClear, directionSet, directionClear };
}

} // namespace cunductor::host
