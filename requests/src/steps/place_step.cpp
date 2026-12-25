#include "place_step.h"

#include <cmath>

#include "names.h"

namespace cunductor::requests {

std::string readStretch(const Json& args, TaskDraft& draft, double& start, double& end)
{
    const Json &bar = args["bar"], &beat = args["beat"], &bars = args["bars"];
    const host::Song& song = *draft.song();
    const double length = end - start;
    if (!bar.isNull() || !beat.isNull()) {
        const std::optional<host::Bar> is = draft.bars.around(start);
        if (const std::string why = readPlace(bar.isNull() && is ? Json(is->number) : bar, beat.isNull() ? Json(1) : beat, draft.bars, start); !why.empty()) return why;
        end = start + length;
    }
    if (!bars.isNull()) {
        const int64_t many = bars.intOr(0);
        const std::optional<host::Bar> first = draft.bars.around(start);
        const std::optional<host::Bar> last = first && many >= 1 && many <= 100000 ? draft.bars.number(first->number + (int)many - 1) : std::nullopt;
        if (!last) return "\"bars\" is how many, from 1";
        end = last->start + last->length + start - first->start;
    }
    if (start < 0 || end > song.length + host::kSamePlace || start > song.length - host::kSamePlace)
        return "the project goes from bar " + std::to_string(song.firstBar) + " to bar " + std::to_string(song.lastBar);
    return {};
}

} // namespace cunductor::requests
