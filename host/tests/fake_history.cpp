#include <chrono>
#include <cmath>
#include <filesystem>

#include "fake_state.h"

namespace cunductor::host {
namespace {

constexpr int kJoins = 10;                  // seconds in which moves of the same values become one row

uint64_t g_names = 1'000'000;

struct Seen {                               // a row of either history
    uint64_t id, state;
    std::string title;
    int second, parts;
    bool done;
};
// The oldest first; the undone ones come after those Undo takes.
std::vector<Seen> all(int which)
{
    std::vector<Seen> out;
    if (which == CU_HIST_MIXER) {
        for (const auto& r : F->mixRows) out.push_back({ r.id, r.state, r.title, r.second, (int)r.moves.size(), true });
        for (size_t i = F->mixUndone.size(); i-- > 0;) out.push_back({ F->mixUndone[i].id, F->mixUndone[i].state, F->mixUndone[i].title, F->mixUndone[i].second, 1, false });
        return out;
    }
    const auto put = [&](FakeCubase::Row& r, bool done) {
        if (!r.named) r.named = ++g_names;
        out.push_back({ r.named, 1, r.title, r.second, 1, done });
    };
    for (auto& r : F->rows) put(r, true);
    for (size_t i = F->undone.size(); i-- > 0;) put(F->undone[i], false);
    return out;
}
int status() { return !F->key ? CU_HIST_NO_PROJECT : F->historyFails ? CU_HIST_FAULT : CU_HIST_OK; }

int point(int which, CuHistPoint* out)
{
    if (const int s = status()) return s;
    *out = { out->structSize, F->clock };
    out->project = F->key;
    for (const Seen& r : all(which)) {
        if (r.done) out->row = r.id, out->state = r.state;
        else if (!out->redoRow) out->redoRow = out->redoTop = r.id;
        else out->redoTop = r.id;
    }
    return CU_HIST_OK;
}
uint32_t since(const std::vector<Seen>& list, size_t i, const CuHistPoint& p)
{
    const auto at = [&](uint64_t id) { return std::find_if(list.begin(), list.end(), [&](const Seen& r) { return r.id == id; }) - list.begin(); };
    const size_t end = list.size(), top = (size_t)at(p.row), redo = (size_t)at(p.redoRow), last = (size_t)at(p.redoTop);
    const Seen& r = list[i];
    if (p.row && top == end) return r.second >= p.secondOfDay ? CU_HIST_ROW_NEW | CU_HIST_ROW_BY_TIME : 0u;
    if (p.row && i == top && r.state != p.state) return CU_HIST_ROW_CHANGED;
    if (p.row && i <= top) return r.done ? 0u : (uint32_t)CU_HIST_ROW_UNDONE;
    if (p.redoRow && redo != end && last != end && i >= redo && i <= last) return r.done ? (uint32_t)CU_HIST_ROW_REDONE : 0u;
    return CU_HIST_ROW_NEW;
}
int rows(int which, const CuHistPoint* from, CuHistRow* out, int cap)
{
    if (const int s = status()) return s;
    if (from && from->project != F->key) return CU_HIST_OTHER_PROJECT;
    const std::vector<Seen> list = all(which);
    int n = 0;
    for (size_t i = list.size(); i-- > 0;) {
        const uint32_t how = from ? since(list, i, *from) : 0u;
        if (from && !how) continue;
        if (out && n < cap) {
            out[n] = { sizeof(CuHistRow), how | (list[i].done ? CU_HIST_ROW_DONE : 0u), list[i].id, list[i].state, list[i].second, list[i].parts };
            snprintf(out[n].titleUtf8, sizeof out[n].titleUtf8, "%s", list[i].title.c_str());
        }
        ++n;
    }
    return n;
}

int mixChanges(uint64_t row, CuHistMixChange* out, int cap)
{
    if (const int s = status()) return s;
    const FakeCubase::MixRow* r = nullptr;
    for (const auto* list : { &F->mixRows, &F->mixUndone })
        for (const auto& x : *list)
            if (x.id == row) r = &x;
    if (!r) return CU_HIST_GONE;
    for (int i = 0; out && i < cap && i < (int)r->moves.size(); ++i) {
        const FakeCubase::MixMove& m = r->moves[(size_t)i];
        CuHistMixChange c{ sizeof c, m.value ? CU_HIST_MIX_VALUE : CU_HIST_MIX_OTHER };
        c.flags = (m.value ? CU_HIST_MIX_HAS_OLD | CU_HIST_MIX_HAS_NEW : 0u) | (m.parameter ? CU_HIST_MIX_PARAMETER : 0u);
        c.tag = m.tag;
        c.deviceId = m.device;
        c.channelId = m.channel;
        for (const auto& t : F->tracks)
            if (t.channel == m.channel) {
                c.track = handle(t.handle);
                snprintf(c.channelUtf8, sizeof c.channelUtf8, "%s", t.name.c_str());
            }
        c.oldNorm = m.old;
        c.newNorm = m.now;
        snprintf(c.deviceUtf8, sizeof c.deviceUtf8, "%s", m.deviceName.c_str());
        snprintf(c.valueUtf8, sizeof c.valueUtf8, "%s", m.name.c_str());
        snprintf(c.oldTextUtf8, sizeof c.oldTextUtf8, "%s", m.oldText.c_str());
        snprintf(c.newTextUtf8, sizeof c.newTextUtf8, "%s", m.nowText.c_str());
        out[i] = c;
    }
    return (int)r->moves.size();
}

// What a row did to the tracks, from how they were before and after it.
std::vector<CuHistEditItem> itemsOf(const FakeCubase::Row& r)
{
    using Track = FakeCubase::Track;
    std::vector<CuHistEditItem> out;
    const auto add = [&](int kind, int object, const Track& t, const std::string& name) -> CuHistEditItem& {
        CuHistEditItem i{ sizeof i, kind, object, 1 };
        i.track = F->track(t.handle) ? handle(t.handle) : nullptr;
        snprintf(i.nameUtf8, sizeof i.nameUtf8, "%s", name.c_str());
        if (object != CU_HIST_OBJ_TRACK) snprintf(i.trackUtf8, sizeof i.trackUtf8, "%s", t.name.c_str());
        out.push_back(i);
        return out.back();
    };
    const auto nameOf = [](const FakeCubase::Audio& a) { return a.name.empty() ? std::filesystem::path(a.file).stem().string() : a.name; };
    const auto rename = [](CuHistEditItem& i, const std::string& old) { snprintf(i.oldNameUtf8, sizeof i.oldNameUtf8, "%s", old.c_str()); };
    for (const Track& t : r.before)
        if (!find(r.after, t.handle)) add(CU_HIST_EDIT_DELETED, CU_HIST_OBJ_TRACK, t, t.name).flags = F->track(t.handle) ? 0u : (uint32_t)CU_HIST_ITEM_GONE;
    for (const Track& t : r.after) {
        const Track* was = find(r.before, t.handle);
        if (!was) {
            add(CU_HIST_EDIT_ADDED, CU_HIST_OBJ_TRACK, t, t.name);
            continue;
        }
        if (was->name != t.name) rename(add(CU_HIST_EDIT_RENAMED, CU_HIST_OBJ_TRACK, t, t.name), was->name);
        for (const auto& [id, p] : was->parts)
            if (!t.parts.count(id)) add(CU_HIST_EDIT_DELETED, CU_HIST_OBJ_PART, t, p.name);
        for (const auto& [id, p] : t.parts) {
            const auto old = was->parts.find(id);
            if (old == was->parts.end()) {
                add(CU_HIST_EDIT_ADDED, CU_HIST_OBJ_PART, t, p.name);
                continue;
            }
            const FakeCubase::Part& o = old->second;
            if (o.name != p.name) rename(add(CU_HIST_EDIT_RENAMED, CU_HIST_OBJ_PART, t, p.name), o.name);
            if (o.start != p.start) add(CU_HIST_EDIT_MOVED, CU_HIST_OBJ_PART, t, p.name);
            else if (o.end != p.end) add(CU_HIST_EDIT_RESIZED, CU_HIST_OBJ_PART, t, p.name);
            else if (o.muted != p.muted) add(CU_HIST_EDIT_CHANGED, CU_HIST_OBJ_PART, t, p.name);
            const auto notes = [&](const FakeCubase::Part& in, const FakeCubase::Part& other, int kind) {
                int n = 0;
                for (const auto& [note, x] : in.notes) n += !other.notes.count(note);
                if (!n) return;
                CuHistEditItem& i = add(kind, CU_HIST_OBJ_NOTE, t, "");
                i.count = n;
                snprintf(i.partUtf8, sizeof i.partUtf8, "%s", p.name.c_str());
            };
            notes(o, p, CU_HIST_EDIT_DELETED);
            notes(p, o, CU_HIST_EDIT_ADDED);
        }
        for (const auto& [id, a] : was->audio)
            if (!t.audio.count(id)) add(CU_HIST_EDIT_DELETED, CU_HIST_OBJ_EVENT, t, nameOf(a));
        for (const auto& [id, a] : t.audio) {
            const auto old = was->audio.find(id);
            if (old != was->audio.end() && old->second == a) continue;
            const int kind = old == was->audio.end() ? CU_HIST_EDIT_ADDED : old->second.start != a.start ? CU_HIST_EDIT_MOVED : old->second.end != a.end ? CU_HIST_EDIT_RESIZED : CU_HIST_EDIT_CHANGED;
            add(kind, CU_HIST_OBJ_EVENT, t, nameOf(a));
        }
    }
    return out;
}
int editItems(uint64_t row, CuHistEditItem* out, int cap)
{
    if (const int s = status()) return s;
    for (const auto* list : { &F->rows, &F->undone })
        for (const auto& r : *list) {
            if (!r.named || r.named != row) continue;
            const std::vector<CuHistEditItem> items = itemsOf(r);
            for (int i = 0; out && i < cap && i < (int)items.size(); ++i) out[i] = items[(size_t)i];
            return (int)items.size();
        }
    return CU_HIST_GONE;
}

} // namespace

void took(int ms)
{
    F->spent += std::chrono::milliseconds(ms);
}

void FakeCubase::moved(std::vector<MixMove> moves)
{
    if (moves.empty()) return;
    const bool same = !mixRows.empty() && mixUndone.empty() && std::equal(moves.begin(), moves.end(), mixRows.back().moves.begin(), mixRows.back().moves.end(),
                                                    [](const MixMove& a, const MixMove& b) { return a.value && b.value && a.device == b.device && a.tag == b.tag; });
    if (same && !std::exchange(mixApart, false) && clock - mixRows.back().second <= kJoins) {
        MixRow& r = mixRows.back();
        bool back = true;
        for (size_t i = 0; i < moves.size(); ++i) {
            r.moves[i].now = moves[i].now;
            r.moves[i].nowText = moves[i].nowText;
            back &= std::fabs(r.moves[i].now - r.moves[i].old) < 1e-6;
        }
        r.second = clock;
        ++r.state;
        if (back) mixRows.pop_back();
        return;
    }
    mixApart = false;
    mixUndone.clear();
    const MixMove& last = moves.back();
    const std::string title = last.deviceName.empty() ? last.name : last.deviceName + " / " + last.name;
    mixRows.push_back({ ++g_names, title, std::move(moves), clock });
}

void FakeCubase::undoMix()
{
    if (mixRows.empty()) return;
    for (const MixMove& m : mixRows.back().moves)
        if (m.tag == 0x401) channels[m.channel].volume = m.old * 102.04 - 90;       // as fake_mixer places it
    mixUndone.push_back(std::move(mixRows.back()));
    mixRows.pop_back();
}

void fakeHistory(CuHistoryApi& h)
{
    h = { CU_HISTORY_API_VERSION, sizeof h };
    h.point = point;
    h.rows = rows;
    h.mixChanges = mixChanges;
    h.editItems = editItems;
}

void fakeMixerHistory(CuMixerHistoryApi& h)
{
    h = { CU_MIXER_HISTORY_API_VERSION, sizeof h };
    h.resetMergeWindow = [] { return F->mixApart = true, 1; };
    h.keepApart = [] { return F->mixApart = true, 1; };
}

} // namespace cunductor::host
