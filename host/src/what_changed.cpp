// The only file that calls the core service cubays.exp.history.
#include "cunductor/what_changed.h"

#include <cubays/service_history.h>

#include <algorithm>

#include "cunductor/edit_history.h"
#include "internal.h"
#include "plugins_api.h"

namespace cunductor::host {

struct HistoryPoint {
    CuHistPoint mixer{ sizeof(CuHistPoint) }, edit{ sizeof(CuHistPoint) };
};

namespace {

const CuHistoryApi* R = nullptr;
std::string g_missing = "Cunductor has not started";

std::string inDb(std::string text)          // of a fader: Cubase leaves the unit out here
{
    return text.empty() || text.ends_with("dB") ? text : text + " dB";
}
int number(History which) { return which == History::Mixer ? CU_HIST_MIXER : CU_HIST_EDIT; }
uint64_t handleOf(CuTrack t) { return (uint64_t)(uintptr_t)t; }

// Asks how many there are, then for all of them. Empty = the service has refused.
template <class Item, class Read>
std::optional<std::vector<Item>> readAll(Read read, size_t most = SIZE_MAX)
{
    const int count = read(nullptr, 0);
    if (count < 0) return std::nullopt;
    std::vector<Item> all(std::min((size_t)count, most));
    if (all.empty()) return all;
    all[0].structSize = sizeof(Item);
    const int got = read(all.data(), (int)all.size());
    if (got < 0) return std::nullopt;
    all.resize(std::min((size_t)got, all.size()));
    return all;
}

constexpr uint32_t kFader = 0x401;       // Cubase's own tag for the volume, the same on every channel

const char* objectName(int object)
{
    switch (object) {
    case CU_HIST_OBJ_TRACK: return "track";
    case CU_HIST_OBJ_PART: return "part";
    case CU_HIST_OBJ_EVENT: return "audio event";
    case CU_HIST_OBJ_NOTE: return "note";
    case CU_HIST_OBJ_CONTROLLER: return "controller";
    case CU_HIST_OBJ_POINT: return "automation point";
    case CU_HIST_OBJ_LANE: return "lane";
    default: return "thing";
    }
}
const char* kindName(int kind)
{
    switch (kind) {
    case CU_HIST_EDIT_DELETED: return "deleted";
    case CU_HIST_EDIT_ADDED: return "added";
    case CU_HIST_EDIT_RENAMED: return "renamed";
    case CU_HIST_EDIT_MOVED: return "moved";
    case CU_HIST_EDIT_RESIZED: return "resized";
    default: return "changed";
    }
}

} // namespace

void startHistory(const CuHost* h)
{
    R = cuGetHistoryApi(h);
    g_missing.clear();
    if (!R) g_missing = "this Cubays core cannot tell what the rows of Cubase's histories changed";
#define NEED(fn) \
    if (R && !CU_SVC_HAS_FN(CuHistoryApi, R, fn)) { R = nullptr; g_missing = "the history service of this Cubays core has no " #fn; }
    NEED(point)
    NEED(rows)
    NEED(mixChanges)
    NEED(editItems)
#undef NEED
}

std::string changesMissing() { return g_missing; }

HistoryPointRef historyPoint()
{
    auto p = std::make_shared<HistoryPoint>();
    if (!R || R->point(CU_HIST_MIXER, &p->mixer) != CU_HIST_OK || R->point(CU_HIST_EDIT, &p->edit) != CU_HIST_OK) return nullptr;
    return p;
}

std::string editsAt()
{
    CuHistPoint p{ sizeof p };
    if (!R || R->point(CU_HIST_EDIT, &p) != CU_HIST_OK) return {};
    std::string at;
    for (const uint64_t n : { p.project, p.row, p.state, p.redoRow, p.redoTop }) at += std::to_string(n) + ' ';
    return at;
}

int secondNow()
{
    CuHistPoint p{ sizeof p };
    return R && R->point(CU_HIST_EDIT, &p) == CU_HIST_OK ? p.secondOfDay : 0;
}

std::optional<std::vector<ChangeRow>> changeRows(History which, const HistoryPointRef& since, size_t most)
{
    if (!R) return std::nullopt;
    const CuHistPoint* from = !since ? nullptr : which == History::Mixer ? &since->mixer : &since->edit;
    const auto all = readAll<CuHistRow>([&](CuHistRow* out, int cap) { return R->rows(number(which), from, out, cap); }, most);
    if (!all) return std::nullopt;
    std::vector<ChangeRow> out;
    for (const CuHistRow& r : *all) out.push_back({ r.row, r.state, r.titleUtf8, r.secondOfDay, (r.flags & CU_HIST_ROW_DONE) != 0 });
    if (which == History::Mixer || from) return out;
    // Whose they are only the other list says, which has the same rows in the same order.
    const std::vector<HistoryRow> whose = historyRows(most);
    for (size_t i = 0; i < out.size() && i < whose.size(); ++i) out[i].ours = whose[i].id && whose[i].title == out[i].title && whose[i].done == out[i].done;
    return out;
}

std::optional<std::vector<MixChange>> mixChanges(uint64_t row)
{
    if (!R) return std::nullopt;
    const auto all = readAll<CuHistMixChange>([&](CuHistMixChange* out, int cap) { return R->mixChanges(row, out, cap); });
    if (!all) return std::nullopt;
    std::vector<MixChange> out;
    for (const CuHistMixChange& c : *all) {
        MixChange m;
        m.value = c.kind == CU_HIST_MIX_VALUE;
        m.parameter = (c.flags & CU_HIST_MIX_PARAMETER) != 0;
        m.gone = (c.flags & CU_HIST_MIX_DEVICE_GONE) != 0;
        m.fader = m.value && !m.parameter && c.tag == kFader;
        m.device = plugins::known(c.deviceId);
        m.channel = c.channelId;
        m.track = handleOf(c.track);
        m.tag = c.tag;
        if (c.flags & CU_HIST_MIX_HAS_OLD) m.old = c.oldNorm;
        if (c.flags & CU_HIST_MIX_HAS_NEW) m.now = c.newNorm;
        m.channelName = c.channelUtf8;
        m.deviceName = c.deviceUtf8;
        m.name = c.valueUtf8;
        m.oldText = c.oldTextUtf8;
        m.nowText = c.newTextUtf8;
        if (m.fader) m.oldText = inDb(std::move(m.oldText)), m.nowText = inDb(std::move(m.nowText));
        out.push_back(std::move(m));
    }
    return out;
}

std::optional<std::vector<EditItem>> editItems(uint64_t row)
{
    if (!R) return std::nullopt;
    const auto all = readAll<CuHistEditItem>([&](CuHistEditItem* out, int cap) { return R->editItems(row, out, cap); });
    if (!all) return std::nullopt;
    std::vector<EditItem> out;
    for (const CuHistEditItem& i : *all)
        out.push_back({ std::string(objectName(i.object)) + ' ' + kindName(i.kind), i.count, handleOf(i.track), i.nameUtf8, i.oldNameUtf8, i.partUtf8, i.trackUtf8, i.fromTrackUtf8 });
    return out;
}

Titled titled(const std::string& title)
{
    const auto is = [&](const char* english) { return title == english || title == cubasesWord(english); };
    return is("Mute Events") ? Titled::Muted : is("Unmute Events") ? Titled::Unmuted : is("Set Volume") ? Titled::Volume : Titled::Other;
}

} // namespace cunductor::host
