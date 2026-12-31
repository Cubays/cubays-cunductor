#include "changes_rows.h"

#include <algorithm>

#include "cunductor/own_change.h"
#include "cunductor/slice.h"

namespace cunductor::requests {
namespace {

constexpr size_t kInDetail = 100;       // rows of the Edit History: with two thousand in it Cubays takes 30 ms for one
constexpr size_t kNewest = 2000;        // rows looked through for those of ours

} // namespace

HistoryRows::Reading HistoryRows::begin(const host::HistoryPointRef& since)
{
    learn(kNewest);
    Reading r{ host::changeRows(host::History::Mixer, since), host::changeRows(host::History::Edit, since) };
    if (r.edit) std::erase_if(*r.edit, [&](const host::ChangeRow& row) { return ours_.contains(row.row); });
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
            if (known == moves_.end() || known->second.state != row.state) moves_[row.row] = { row.state, host::mixChanges(row.row).value_or(std::vector<host::MixChange>()) };
        } else if (all - r.next <= kInDetail && !items_.contains(row.row)) {
            items_[row.row] = host::editItems(row.row).value_or(std::vector<host::EditItem>());
        }
    }
    return true;
}

std::vector<HistoryRows::Row> HistoryRows::rows(host::History which, const Reading& r) const
{
    std::vector<Row> out;
    for (const host::ChangeRow& row : (which == host::History::Mixer ? r.mixer : r.edit).value_or(std::vector<host::ChangeRow>())) {
        Row one{ row };
        if (const auto m = moves_.find(row.row); which == host::History::Mixer && m != moves_.end()) one.moves = m->second.moves;
        one.during = which == host::History::Mixer && host::wroteAround(row.second);
        if (const auto i = items_.find(row.row); which == host::History::Edit && i != items_.end()) one.items = i->second;
        out.push_back(std::move(one));
    }
    return out;
}

void HistoryRows::learn(size_t most)
{
    for (const host::ChangeRow& r : host::changeRows(host::History::Edit, {}, most).value_or(std::vector<host::ChangeRow>()))
        if (r.ours) ours_.insert(r.row);
}

} // namespace cunductor::requests
