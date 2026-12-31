// His changes as the client reads them: equal ones of one moment are one line, with how many and where. First what is louder, deleted,
// muted or unmuted, then the rest, each the newest first; what finds no room is counted. UI thread.
#pragma once
#include <string>
#include <vector>

#include "changes_lines.h"

namespace cunductor::requests {

struct ChangesTold {
    std::vector<Json> lines;
    size_t more = 0;                    // so many lines found no room ...
    Json left = Json::object();         // ... with these changes: {"note added":31}
};
// When there are more than `most` lines, changes further apart become one too, and the knobs of a plug-in one line.
ChangesTold tellChanges(const std::vector<ChangeLine>& all, int now, size_t most);

void setChanges(Json& reply, const char* key, ChangesTold told);       // with "more" and "not_shown"

} // namespace cunductor::requests
