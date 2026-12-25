#include "changes_rows.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "cunductor/slice.h"

namespace cunductor::requests {
namespace {

using What = host::Own::What;

constexpr size_t kNotes = 4000;
constexpr int kDay = 24 * 60 * 60;
constexpr int kRowLate = 5;             // seconds: Cubase makes the row of a write a moment after it ...
constexpr int kHeldLate = 60;           // ... and when he holds a control, only after he has let go
constexpr size_t kInDetail = 100;       // rows of the Edit History: with two thousand in it Cubays takes 30 ms for one
constexpr size_t kNewest = 2000;        // rows looked through for those of ours

std::string withoutDb(std::string s)
{
    if (s.ends_with(" dB")) s.resize(s.size() - 3);
    return s;
}
// Whether a row from `second` can be of this write, when that comes so many seconds late at most.
bool within(const host::Own& own, int second, int late)
{
    return (second - own.began + kDay + 1) % kDay - 1 <= (own.ended - own.began + kDay) % kDay + late;
}
bool sameValue(double a, double b) { return std::fabs(a - b) < 1e-4; }     // single precision in Cubase

} // namespace

namespace {

// The rows that are undone, which are the newest.
std::set<uint64_t> undoneRows(host::History which)
{
    std::set<uint64_t> undone;
    for (const host::ChangeRow& r : host::changeRows(which, {}, kNewest).value_or(std::vector<host::ChangeRow>())) {
        if (r.done) break;
        undone.insert(r.row);
    }
    return undone;
}

// What was undone while we did something is ours to answer for, and what was done again is as it was.
void noteUndone(host::History which, const std::set<uint64_t>& before, std::set<uint64_t>& tookBack)
{
    const std::set<uint64_t> now = undoneRows(which);
    for (const uint64_t row : now)
        if (!before.contains(row)) tookBack.insert(row);
    for (const uint64_t row : before)
        if (!now.contains(row)) tookBack.erase(row);
}

} // namespace

// Whether a write of ours has made this change of a row from `second`.
bool HistoryRows::claim(const host::MixChange& c, int second)
{
    for (auto n = notes_.begin(); n != notes_.end(); ++n) {
        const host::Own& own = n->own;
        // One write of a pan moves the channel's panner and those of its sends that follow it: a value each in the row.
        const std::pair<uint64_t, uint32_t> panner{ c.device, c.tag };
        const bool follows = own.what == What::Mix && own.value == host::MixValue::Pan && std::find(n->panners.begin(), n->panners.end(), panner) == n->panners.end();
        if ((n->used && !follows) || !within(own, second, kHeldLate)) continue;
        const bool soon = within(own, second, kRowLate);
        const bool here = own.channel && (c.channel == own.channel || c.device == own.channel), sameDevice = own.device && c.device == own.device;
        if (own.what == What::Mix || own.what == What::Parameter) {
            const bool isPan = own.value == host::MixValue::Pan;        // to Cubase that is a parameter of a plug-in, the panner
            if (own.what == What::Mix ? c.parameter != isPan || !here : !sameDevice) {
                if (soon && c.channel && std::find(own.others.begin(), own.others.end(), c.channel) != own.others.end()) return true;
                continue;
            }
            if (own.modulated) {        // by the time alone: its value in the row is not the one we have set
                if (soon) return true;
                continue;
            }
            const bool same = (own.to && c.now && sameValue(*own.to, *c.now)) || (!own.text.empty() && withoutDb(own.text) == withoutDb(c.nowText));
            if (!same) continue;
            // Writes before it on the same value are in this row as well, or have none.
            for (auto old = notes_.begin(); old != n; ++old)
                old->used = old->used || (old->own.what == own.what && old->own.channel == own.channel && old->own.device == own.device && old->own.value == own.value && own.what == What::Mix);
            n->panners.push_back(panner);
            return n->used = true;
        }
        if (!soon) continue;
        if (own.what == What::Slot && ((here && !c.value) || sameDevice)) return true;
        if (own.what == What::Route && here && !c.parameter) return true;
        if (own.what == What::Sound && sameDevice) return true;
    }
    return false;
}

void HistoryRows::readMoves(const host::ChangeRow& row)
{
    auto read = host::mixChanges(row.row);
    Read known;
    if (const auto k = moves_.find(row.row); k != moves_.end()) known = std::move(k->second);
    Read now{ row.state, {} };
    for (host::MixChange& c : read.value_or(std::vector<host::MixChange>())) {
        Moved m{ std::move(c) };
        const auto was = std::find_if(known.moves.begin(), known.moves.end(), [&](const Moved& k) { return k.value && m.value && k.device == m.device && k.tag == m.tag; });
        const bool stays = was != known.moves.end() && was->now && m.now && sameValue(*was->now, *m.now);
        m.ours = stays ? was->ours : commands_.contains(row.row) || claim(m, row.second);
        if (was != known.moves.end() && was->ours && !m.ours) m.old = was->now, m.oldText = was->nowText;      // he went on from what we had set
        now.moves.push_back(std::move(m));
    }
    // Nothing is known of what it holds: then its time has to do.
    now.ours = now.moves.empty() && (commands_.contains(row.row) || std::any_of(notes_.begin(), notes_.end(), [&](const Note& n) { return within(n.own, row.second, kRowLate); }));
    moves_[row.row] = std::move(now);
}

HistoryRows::Reading HistoryRows::begin(const host::HistoryPointRef& since)
{
    learn(kNewest);
    Reading r{ host::changeRows(host::History::Mixer, since), host::changeRows(host::History::Edit, since) };
    for (auto* rows : { &r.mixer, &r.edit })
        if (*rows) std::reverse((*rows)->begin(), (*rows)->end());
    return r;
}

bool HistoryRows::turn(Reading& r)
{
    const host::Slice slice;
    const size_t mixer = r.mixer ? r.mixer->size() : 0, all = mixer + (r.edit ? r.edit->size() : 0);
    for (; r.next < all; ++r.next) {
        if (slice.over()) return false;
        const host::ChangeRow& row = r.next < mixer ? (*r.mixer)[r.next] : (*r.edit)[r.next - mixer];
        if (r.next < mixer) {
            const auto known = moves_.find(row.row);
            if (known == moves_.end() || known->second.state != row.state) readMoves(row);
        } else if (all - r.next <= kInDetail && !ours_.contains(row.row) && !items_.contains(row.row)) {
            items_[row.row] = host::editItems(row.row).value_or(std::vector<host::EditItem>());
        }
    }
    return true;
}

std::vector<HistoryRows::Row> HistoryRows::rows(host::History which, const Reading& r) const
{
    std::vector<Row> out;
    if (which == host::History::Mixer) {
        for (const host::ChangeRow& row : r.mixer.value_or(std::vector<host::ChangeRow>())) {
            const auto k = moves_.find(row.row);
            Row one{ row, false, k == moves_.end() ? std::vector<Moved>() : k->second.moves, {} };
            one.ours = k != moves_.end() && (one.moves.empty() ? k->second.ours : std::all_of(one.moves.begin(), one.moves.end(), [](const Moved& m) { return m.ours; }));
            if ((!one.ours || !row.done) && (row.done || !mixTookBack_.contains(row.row))) out.push_back(std::move(one));
        }
        return out;
    }
    for (const host::ChangeRow& row : r.edit.value_or(std::vector<host::ChangeRow>())) {
        const auto k = items_.find(row.row);
        const bool ours = ours_.contains(row.row);
        if (ours ? row.done == tookBack_.contains(row.row) : row.done || !tookBack_.contains(row.row)) out.push_back({ row, ours, {}, k == items_.end() ? std::vector<host::EditItem>() : k->second });
    }
    return out;
}

void HistoryRows::learn(size_t most)
{
    for (const host::ChangeRow& r : host::changeRows(host::History::Edit, {}, most).value_or(std::vector<host::ChangeRow>()))
        if (r.ours) ours_.insert(r.row);
}

void HistoryRows::before(const host::Own& own)
{
    if (own.what != What::Undo && own.what != What::Command) return;
    undoneBefore_ = undoneRows(host::History::Edit);
    if (own.what == What::Command) mixUndoneBefore_ = undoneRows(host::History::Mixer);
}

void HistoryRows::after(const host::Own& own)
{
    if (own.what == What::Edit) return learn(1);
    if (own.what == What::Undo || own.what == What::Command) {
        learn(kNewest);
        noteUndone(host::History::Edit, undoneBefore_, tookBack_);
        if (own.what == What::Undo) return;
        noteUndone(host::History::Mixer, mixUndoneBefore_, mixTookBack_);
        commands_.insert(own.rows.begin(), own.rows.end());
        return;
    }
    if (own.what == What::MidiOut || own.what == What::ExpressionMap) return;
    notes_.push_back({ own });
    if (notes_.size() > kNotes) notes_.pop_front();
}

} // namespace cunductor::requests
