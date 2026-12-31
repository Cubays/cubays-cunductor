// "changes": what he has changed since a round began.      args {"since":"r7","max":25}; since "" = the client's last round,
//   "open" = since the project was opened. The reply is HisChanges::tell's, or {"state":"cannot_tell","why"}.
#include <algorithm>
#include <memory>

#include "cunductor/what_changed.h"
#include "desk_live.h"
#include "list.h"

namespace cunductor::requests {
namespace {

constexpr int64_t kLines = 25;      // without "max"

} // namespace

Work changes(const Request& r)
{
    if (const std::string why = host::changesMissing(); !why.empty()) return inOneTurn(Reply::good(Json::object().set("state", "cannot_tell").set("why", why)));
    if (!liveDesk()) return inOneTurn(Reply::refused(code::stopping));
    const auto telling = liveChanges()->tell(liveDesk()->rounds(), r.process, r.args["since"].str(), (size_t)std::clamp<int64_t>(r.args["max"].intOr(kLines), 1, 500));
    if (!telling) return inOneTurn(Reply::good(Json::object().set("state", "cannot_tell").set("why", "no project is open")));
    return [telling]() -> std::optional<Reply> {
        if (!liveChanges()) return Reply::refused(code::stopping);
        auto told = liveChanges()->turn(*telling);
        return told ? std::optional(Reply::good(std::move(*told))) : std::nullopt;
    };
}

} // namespace cunductor::requests
