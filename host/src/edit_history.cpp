#include "cunductor/edit_history.h"

#include <algorithm>
#include <map>

#include "cunductor/own_change.h"
#include "arrange_api.h"
#include "internal.h"

namespace cunductor::host {
namespace {

std::map<uint64_t, uint64_t> g_one;     // see asOne

uint64_t numberOf(uint64_t row)
{
    const auto one = g_one.find(row);
    return one == g_one.end() ? row : one->second;
}

} // namespace

void startRows() { g_one.clear(); }

std::vector<HistoryRow> historyRows(size_t most)
{
    std::vector<HistoryRow> rows;
    if (!A || !CU_SVC_HAS_FN(CuArrangeApi, A, rowList)) return rows;
    const int count = A->rowList(H, nullptr, 0);
    if (count <= 0) return rows;
    std::vector<CuArrRow> all(std::min((size_t)count, most));
    if (all.empty()) return rows;
    all[0].structSize = sizeof(CuArrRow);
    const int read = A->rowList(H, all.data(), (int)all.size());
    for (int i = 0; i < read && i < (int)all.size(); ++i) rows.push_back({ numberOf(all[i].row), all[i].titleUtf8, all[i].done != 0, all[i].secondOfDay });
    return rows;
}

Outcome undoTo(uint64_t row, bool his)
{
    const OwnChange change({ .what = Own::What::Undo });
    if (his) {
        if (!A || !row || !CU_SVC_HAS_FN(CuArrangeApi, A, rowsUndoAll)) return {};
        int undone = 0;
        Outcome o = takenAway(A->rowsUndoAll(H, row, &undone));
        o.left = !o.ok && undone > 0;
        return o;
    }
    return A && row && CU_SVC_HAS_FN(CuArrangeApi, A, rowsUndo) ? takenAway(A->rowsUndo(H, row)) : Outcome{};
}

Words undoNotNow()
{
    if (!A || !CU_SVC_HAS_FN(CuArrangeApi, A, rowsUndo)) return {};
    const Outcome o = takenAway(A->rowsUndo(H, 0));     // there is no such row, so nothing goes
    return o.later ? o.why : Words();
}

uint64_t asOne(const std::vector<uint64_t>& rows)
{
    for (const uint64_t row : rows)
        if (row != rows.back()) g_one[row] = rows.back();
    return rows.empty() ? 0 : rows.back();
}

uint64_t newestRow()
{
    for (const HistoryRow& r : historyRows())
        if (r.done) return r.id;
    return 0;
}

} // namespace cunductor::host
