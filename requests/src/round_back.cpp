// "put_back": the project as it was before a round.      args {"client":"..","round":"r7"}, with his consent also
//   {"everything":true} or {"also":[2,3]}: what he has changed since goes back too, all of the round or these changes of it
// "put_back_status": how that went.                       args {"round":"r7"}
// "edit_history": the rows of Cubase's Edit History.     args {"max":50}
//   {"rows":[{"title","time":"14:32:05","undone":true,"by":"cunductor"}],"more"}, the newest first: those Redo does again, then those
//   Undo takes back. Titles and times only.
// The first two are answered by Desk::goBack and backResult; {"state":"no_round"} for a round that is not there.
#include <algorithm>

#include "changes_lines.h"
#include "cunductor/edit_history.h"
#include "desk_live.h"
#include "list.h"

namespace cunductor::requests {

Work putBack(const Request& r)
{
    Agreed agreed{ r.args["everything"].boolOr(false), {} };
    for (const Json& n : r.args["also"].items()) agreed.changes.push_back(n.intOr(0));
    return [who = Client{ r.process, r.args["client"].str() }, round = r.args["round"].str(), agreed]() -> std::optional<Reply> {
        if (!liveDesk()) return Reply::refused(code::stopping);
        auto how = liveDesk()->goBack(who, round, agreed);
        return Reply::good(how ? std::move(*how) : Json::object().set("state", "no_round"));
    };
}

Work putBackStatus(const Request& r)
{
    return [round = r.args["round"].str()]() -> std::optional<Reply> {
        if (!liveDesk()) return Reply::refused(code::stopping);
        auto how = liveDesk()->backResult(round);
        return Reply::good(how ? std::move(*how) : Json::object().set("state", "no_round"));
    };
}

Json historyReply(const std::vector<host::HistoryRow>& all, size_t most)
{
    Json rows = Json::array();
    for (size_t i = 0; i < all.size() && i < most; ++i) {
        Json row = Json::object().set("title", all[i].title).set("time", timeText(all[i].secondOfDay));
        if (!all[i].done) row.set("undone", true);
        if (all[i].id) row.set("by", "cunductor");
        rows.push(std::move(row));
    }
    Json j = Json::object().set("rows", std::move(rows));
    if (all.size() > most) j.set("more", (int64_t)(all.size() - most));
    return j;
}

Work editHistory(const Request& r)
{
    const size_t most = (size_t)std::clamp<int64_t>(r.args["max"].intOr(50), 1, 500);
    return [most]() -> std::optional<Reply> { return Reply::good(historyReply(host::historyRows(), most)); };
}

} // namespace cunductor::requests
