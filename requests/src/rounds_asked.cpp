// "done": the client ends its round.     args {"client":"..","summary":"..","title":".."}
// "history": what the rounds did.         args {}: the list      or      {"round":"r7","full":true}: one with its changes
// The replies are Desk::done and Desk::history; {"state":"no_round"} for a round that is not there.
#include "cunductor/host.h"
#include "desk_live.h"
#include "list.h"

namespace cunductor::requests {

Work done(const Request& r)
{
    return [who = Client{ r.process, r.args["client"].str() }, summary = r.args["summary"].str(), title = r.args["title"].str()]() -> std::optional<Reply> {
        return liveDesk() ? Reply::good(liveDesk()->done(who, summary, title)) : Reply::refused(code::stopping);
    };
}

Work history(const Request& r)
{
    return [round = r.args["round"].str(), full = r.args["full"].boolOr(false)]() -> std::optional<Reply> {
        if (!liveDesk()) return Reply::refused(code::stopping);
        if (round.empty()) return Reply::good(liveDesk()->history());
        auto one = liveDesk()->history(round, full);
        return Reply::good(one ? std::move(*one) : Json::object().set("state", "no_round"));
    };
}

} // namespace cunductor::requests
