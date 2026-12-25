// The rows of Cubase's Edit History, as the book of tasks asks for them.
#pragma once
#include <utility>
#include <vector>

#include "cunductor/edit_history.h"
#include "cunductor/edit_host.h"

namespace cunductor::requests {

inline std::vector<edit::HistoryRow> rowsToUndo()
{
    std::vector<edit::HistoryRow> rows;
    for (host::HistoryRow& r : host::historyRows())
        if (r.done && !(r.id && !rows.empty() && rows.back().id == r.id)) rows.push_back({ r.id, std::move(r.title) });      // see host::asOne
    return rows;
}

inline edit::Progress undoTo(uint64_t row, bool his)
{
    using S = edit::Progress::Status;
    const host::Outcome o = host::undoTo(row, his);
    return { o.ok ? S::Done : o.later && o.left ? S::Working : o.later ? S::NotNow : S::Nothing, o.why };
}

} // namespace cunductor::requests
