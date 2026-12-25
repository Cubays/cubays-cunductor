// The only file that calls the core service cubays.exp.expression.
#include "cunductor/expression.h"

#include <cubays/service_expression.h>

#include <algorithm>
#include <cmath>
#include <map>

#include "arrange_api.h"
#include "cunductor/mixer.h"
#include "cunductor/own_change.h"
#include "cunductor/song_part.h"
#include "cunductor/texts.h"
#include "internal.h"
#include "part_numbers.h"

namespace cunductor::host {
namespace {

const CuExpressionApi* E = nullptr;

constexpr double kTick = 1.0 / 480;
constexpr double kSameValue = 1e-4;     // Cubase keeps them shorter than they are written

CuTrack handle(uint64_t track) { return (CuTrack)(uintptr_t)track; }
CuExprKey keyOf(const ExpressionKey& k) { return { (int32_t)k.kind, k.number }; }
ExpressionKey keyOf(const CuExprKey& k) { return { (ExpressionKind)k.kind, k.number }; }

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

Outcome outcomeOf(int status)
{
    switch (status) {
    case CU_EXPR_NO_MAP: return { false, say("the track has no expression map, or the project does not have that one") };
    case CU_EXPR_OTHER_SORT: return { false, say("the expression map has this articulation for another use now") };
    case CU_EXPR_NOT_A_MAP: return { false, say("the file is no expression map that Cubase can read") };
    default: return outcome(status);
    }
}

const Articulation* find(const std::vector<Articulation>& all, const Mark& mark, bool direction)
{
    const auto a = std::find_if(all.begin(), all.end(), [&](const Articulation& x) { return x.direction == direction && x.mark == mark; });
    return a == all.end() ? nullptr : &*a;
}
Outcome notInMap(const std::string& name) { return { false, say("the expression map has no articulation \"{0}\" now", name) }; }

std::vector<CuArrNoteId> numbersOf(CuArrPartId part, const std::vector<uint64_t>& notes)
{
    const NotesNow noteNow(part);
    std::vector<CuArrNoteId> out;
    for (const uint64_t n : notes) out.push_back(noteNow(n));
    return out;
}

std::vector<CuExprDirection> directionsOf(uint64_t part)
{
    return readAll<CuExprDirection>([p = partNow(part)](CuExprDirection* out, int cap) { return E->directionList(p, out, cap); });
}

} // namespace

void startExpression(const CuHost* h) { E = cuGetExpressionApi(h); }
void stopExpression() { E = nullptr; }

std::string expressionMissing()
{
    if (!A) return arrangeMissing();
    return E ? std::string() : "this Cubays core cannot read or write expression in this Cubase version";
}

std::vector<Expression> expressionsOf(uint64_t track)
{
    std::vector<Expression> out;
    if (!E || !track) return out;
    for (const CuExprInfo& i : readAll<CuExprInfo>([&](CuExprInfo* o, int cap) { return E->expressionList(handle(track), o, cap); }))
        out.push_back({ keyOf(i.key), i.nameUtf8, i.shortUtf8, i.unitUtf8, (i.flags & CU_EXPR_BIPOLAR) != 0, (i.flags & CU_EXPR_ONE_SHOT) != 0, i.steps > 0 });
    return out;
}

bool samePoints(const std::vector<ExpressionPoint>& a, const std::vector<ExpressionPoint>& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const ExpressionPoint& x, const ExpressionPoint& y) { return std::fabs(x.at - y.at) < kTick && std::fabs(x.value - y.value) < kSameValue; });
}

std::vector<std::optional<Played>> played(uint64_t part, const std::vector<uint64_t>& notes)
{
    std::vector<std::optional<Played>> out(notes.size());
    const std::optional<Part> p = E ? readPart(part) : std::nullopt;
    if (!p) return out;
    const std::optional<std::string> map = mapOfTrack(p->track);
    const std::vector<Articulation> articulations = map ? articulationsOf(*map) : std::vector<Articulation>();
    const CuArrPartId now = partNow(part);
    const std::vector<CuArrNoteId> ids = numbersOf(now, notes);
    for (size_t i = 0; i < ids.size(); ++i) {
        CuExprNote info{ sizeof info };
        if (E->noteInfo(now, ids[i], &info) != CU_ARR_OK) continue;
        Played is;
        is.release = info.releasePpq;
        if (info.expressions > 0)
            for (const CuExprUsed& u : readAll<CuExprUsed>([&](CuExprUsed* o, int cap) { return E->curveList(now, ids[i], o, cap); })) {
                ExpressionCurve c{ keyOf(u.key), {} };
                for (const CuExprPoint& q : readAll<CuExprPoint>([&](CuExprPoint* o, int cap) { return E->curveGet(now, ids[i], &u.key, o, cap); })) c.points.push_back({ q.ppq, q.value });
                is.curves.push_back(std::move(c));
            }
        if (!articulations.empty())
            for (const int32_t n : readAll<int32_t>([&](int32_t* o, int cap) { return E->noteArticulations(now, ids[i], o, cap); }))
                if (n >= 0 && (size_t)n < articulations.size()) is.marks.push_back(articulations[(size_t)n].mark);
        out[i] = std::move(is);
    }
    return out;
}

Outcome writeCurve(uint64_t part, uint64_t note, const ExpressionKey& key, const std::vector<ExpressionPoint>& points)
{
    const CuArrPartId now = partNow(part);
    std::vector<CuExprPoint> list;
    for (const ExpressionPoint& p : points) list.push_back({ p.at, p.value, p.line ? (uint32_t)CU_EXPR_POINT_RAMP : 0u, 0 });
    const CuExprKey k = keyOf(key);
    return outcomeOf(E->curveSet(H, now, numbersOf(now, { note })[0], &k, list.data(), (int)list.size()));
}

Outcome playLike(uint64_t part, const std::vector<uint64_t>& notes, const std::vector<Played>& like)
{
    const std::vector<std::optional<Played>> is = played(part, notes);
    std::map<int, std::vector<uint64_t>> cleared;                       // by the group
    std::map<std::pair<int, std::string>, std::vector<uint64_t>> marked;
    const CuArrPartId now = partNow(part);
    for (size_t i = 0; i < notes.size(); ++i) {
        if (!is[i]) continue;
        const auto curveIn = [](const Played& p, const ExpressionKey& key) {
            const auto c = std::find_if(p.curves.begin(), p.curves.end(), [&](const ExpressionCurve& x) { return x.key == key; });
            return c == p.curves.end() ? nullptr : &*c;
        };
        // First the release part: the points have to fit into it.
        if (std::fabs(is[i]->release - like[i].release) > kTick)
            if (const Outcome o = outcomeOf(E->releaseSet(H, now, numbersOf(now, { notes[i] })[0], like[i].release)); !o.ok) return o;
        for (const ExpressionCurve& c : is[i]->curves)
            if (!curveIn(like[i], c.key))
                if (const Outcome o = writeCurve(part, notes[i], c.key, {}); !o.ok) return o;
        for (const ExpressionCurve& c : like[i].curves)
            if (const ExpressionCurve* there = curveIn(*is[i], c.key); !there || !samePoints(there->points, c.points))
                if (const Outcome o = writeCurve(part, notes[i], c.key, c.points); !o.ok) return o;
        const auto has = [](const Played& p, const Mark& m) { return std::find(p.marks.begin(), p.marks.end(), m) != p.marks.end(); };
        for (const Mark& m : is[i]->marks)
            if (!has(like[i], m)) cleared[m.group].push_back(notes[i]);
        for (const Mark& m : like[i].marks)
            if (!has(*is[i], m)) marked[{ m.group, m.name }].push_back(notes[i]);
    }
    for (const auto& [group, list] : cleared)
        if (const Outcome o = clearMarks(part, list, group); !o.ok) return o;
    for (const auto& [mark, list] : marked)
        if (const Outcome o = setMark(part, list, { mark.first, mark.second }); !o.ok) return o;
    return { true, {} };
}

std::vector<std::string> mapNames()
{
    std::vector<std::string> out;
    if (E)
        for (const CuExprMap& m : readAll<CuExprMap>([](CuExprMap* o, int cap) { return E->mapList(o, cap); })) out.push_back(m.nameUtf8);
    return out;
}

std::optional<std::string> mapOfTrack(uint64_t track)
{
    CuExprMap m{ sizeof m };
    return E && track && E->mapOfTrack(handle(track), &m) == CU_ARR_OK ? std::optional<std::string>(m.nameUtf8) : std::nullopt;
}

std::vector<Articulation> articulationsOf(const std::string& map)
{
    std::vector<Articulation> out;
    if (E)
        for (const CuExprArticulation& a : readAll<CuExprArticulation>([&](CuExprArticulation* o, int cap) { return E->articulationList(map.c_str(), o, cap); }))
            out.push_back({ { a.group, a.nameUtf8 }, a.number, a.isDirection != 0, a.textUtf8, a.groupUtf8 });
    return out;
}

std::vector<MapSlot> slotsOf(const std::string& map)
{
    std::vector<MapSlot> out;
    if (!E) return out;
    for (const CuExprSlot& s : readAll<CuExprSlot>([&](CuExprSlot* o, int cap) { return E->slotList(map.c_str(), o, cap); })) {
        MapSlot slot{ s.nameUtf8, {}, s.remoteKey, s.remoteIsProgram != 0, {} };
        slot.articulations.assign(s.articulations, s.articulations + std::clamp(s.articulationCount, 0, CU_EXPR_SLOT_ARTICULATIONS));
        for (int i = 0; i < std::min(s.messageCount, CU_EXPR_SLOT_MESSAGES); ++i) slot.messages.push_back({ s.messages[i].status, s.messages[i].data1, s.messages[i].data2 });
        out.push_back(std::move(slot));
    }
    return out;
}

Outcome loadMap(const std::string& file, std::string& name)
{
    CuExprMap m{ sizeof m };
    const Outcome o = outcomeOf(E->mapLoad(H, file.c_str(), &m));
    if (o.ok) name = m.nameUtf8;
    return o;
}

Outcome setMap(uint64_t track, const std::string& map)
{
    const OwnChange change({ .what = Own::What::ExpressionMap, .channel = channelOf(track) });
    return outcomeOf(E->mapSet(H, handle(track), map.empty() ? nullptr : map.c_str()));
}

Outcome setMark(uint64_t part, const std::vector<uint64_t>& notes, const Mark& mark)
{
    const std::optional<Part> p = readPart(part);
    const std::optional<std::string> map = p ? mapOfTrack(p->track) : std::nullopt;
    if (!map) return outcomeOf(CU_EXPR_NO_MAP);
    const std::vector<Articulation> all = articulationsOf(*map);
    const Articulation* a = find(all, mark, false);
    if (!a) return notInMap(mark.name);
    const CuArrPartId now = partNow(part);
    const std::vector<CuArrNoteId> ids = numbersOf(now, notes);
    return outcomeOf(E->articulationSet(H, now, ids.data(), (int)ids.size(), a->number));
}

Outcome clearMarks(uint64_t part, const std::vector<uint64_t>& notes, int group)
{
    const CuArrPartId now = partNow(part);
    const std::vector<CuArrNoteId> ids = numbersOf(now, notes);
    return outcomeOf(E->articulationClear(H, now, ids.data(), (int)ids.size(), group));
}

std::vector<Held> heldIn(uint64_t part, int group, double from, double to)
{
    const std::optional<Part> p = E ? readPart(part) : std::nullopt;
    const std::optional<std::string> map = p ? mapOfTrack(p->track) : std::nullopt;
    if (!map) return {};
    const std::vector<Articulation> all = articulationsOf(*map);
    const auto nameOf = [&](const CuExprDirection& d) { return d.number >= 0 && (size_t)d.number < all.size() ? all[(size_t)d.number].mark.name : std::string(); };

    // Cubase looks at the directions of all parts of the track, also those outside of their borders, but not of muted ones. Of two at
    // one position the one in the part further behind counts.
    std::vector<CuExprDirection> there;
    for (const uint64_t one : partsOf(p->track))
        if (one == part || !readPart(one).value_or(Part{ .muted = true }).muted)
            for (const CuExprDirection& d : directionsOf(one))
                if (d.group == group) there.push_back(d);
    std::stable_sort(there.begin(), there.end(), [](const CuExprDirection& a, const CuExprDirection& b) { return a.ppq < b.ppq - kSamePlace; });

    // The core ends one a tick before its part does: that is the end of the part.
    const double end = std::min(to - kSamePlace, p->end - kTick - kSamePlace);
    std::vector<Held> out{ { from, {} } };
    for (const CuExprDirection& d : there) {
        if (d.ppq >= end) break;
        if (d.ppq <= out.back().at + kSamePlace) out.back().name = nameOf(d);
        else out.push_back({ d.ppq, nameOf(d) });
    }
    for (size_t i = 1; i < out.size();) out[i].name == out[i - 1].name ? void(out.erase(out.begin() + (ptrdiff_t)i)) : void(++i);
    return out;
}

std::optional<InTheWay> inTheWay(uint64_t part, int group, const std::string& name, double from, double to)
{
    const std::optional<Part> p = E ? readPart(part) : std::nullopt;
    const std::optional<std::string> map = p ? mapOfTrack(p->track) : std::nullopt;
    if (!map) return std::nullopt;
    const std::vector<Articulation> all = articulationsOf(*map);
    bool behind = false;
    for (const uint64_t one : partsOf(p->track)) {
        if (one == part) behind = true;
        else if (const std::optional<Part> other = behind ? readPart(one) : std::nullopt; other && !other->muted)
            for (const CuExprDirection& d : directionsOf(one))
                if (d.group == group && d.ppq >= from - kSamePlace && d.ppq < std::min(to, p->end - kTick) - kSamePlace)
                    if (const std::string is = d.number >= 0 && (size_t)d.number < all.size() ? all[(size_t)d.number].mark.name : ""; is != name)
                        return InTheWay{ other->name, { d.ppq, is }, d.ppq < other->start - kSamePlace };
    }
    return std::nullopt;
}

Outcome setHeld(uint64_t part, int group, const std::string& name, double from, double to)
{
    const CuArrPartId now = partNow(part);
    const auto told = [](int status) { return status == CU_ARR_FAILED ? Outcome{ false, say("an articulation in another part of the track holds here too") } : outcomeOf(status); };
    if (name.empty()) return told(E->directionClear(H, now, group, from, to));
    const std::optional<Part> p = readPart(part);
    const std::optional<std::string> map = p ? mapOfTrack(p->track) : std::nullopt;
    if (!map) return outcomeOf(CU_EXPR_NO_MAP);
    const std::vector<Articulation> all = articulationsOf(*map);
    const Articulation* a = find(all, { group, name }, true);
    return a ? told(E->directionSet(H, now, a->number, from, to)) : notInMap(name);
}

std::optional<int> articulatedNotes(uint64_t part)
{
    const std::optional<Part> p = E ? readPart(part) : std::nullopt;
    if (!p) return std::nullopt;
    if (!mapOfTrack(p->track)) return 0;            // Cubase tells none then
    const CuArrPartId now = partNow(part);
    std::vector<uint64_t> ids;
    for (const Note& n : notesOf(part)) ids.push_back(n.id);
    int with = 0;
    for (const CuArrNoteId id : numbersOf(now, ids)) with += E->noteArticulations(now, id, nullptr, 0) > 0;
    return with;
}

} // namespace cunductor::host
