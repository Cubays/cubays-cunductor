#include "selection.h"

#include <algorithm>

namespace cunductor::host {

Choice choose(const std::vector<Row>& list, const void* active, bool activeAlive)
{
    Choice c{ Selection::None, {}, false, 0 };
    for (int i = 0; i < (int)list.size(); ++i)
        if (list[i].selected) c.rows.push_back(i);

    auto it = std::find_if(list.begin(), list.end(), [&](const Row& r) { return r.handle == active; });
    const bool listed = active && it != list.end();
    c.hidden = active && !listed;
    c.count = (int)c.rows.size() + (c.hidden ? 1 : 0);

    // The list and the active track disagree, so one of them is from before a change: naming either could name the wrong track.
    if ((listed && !it->selected) || (c.hidden && !activeAlive)) c.selection = Selection::Changing;
    else if (c.count > 1) c.selection = Selection::Several;
    else if (c.count == 1) c.selection = active ? Selection::Track : Selection::NotCovered;
    else if (list.empty()) c.selection = Selection::NoTracks;
    return c;
}

} // namespace cunductor::host
