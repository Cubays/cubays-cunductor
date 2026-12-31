#include "his_changes.h"

#include <utility>

#include "changes_told.h"
#include "round_view.h"

namespace cunductor::requests {
namespace {

constexpr size_t kBooks = 8;                    // projects
constexpr size_t kFewRows = 64;                 // looked through after each answer for new ones of ours

bool hasRows()
{
    const auto any = [](host::History which) { const auto rows = host::changeRows(which, {}, 1); return !rows || !rows->empty(); };
    return any(host::History::Mixer) || any(host::History::Edit);
}

} // namespace

// One question of a client on its way.
class HisChanges::Telling {
public:
    std::string round;                          // "" = since the project was opened, "?" = no such round
    Mark since;
    uint64_t project = 0;
    size_t most = 0;
    std::optional<HistoryRows::Reading> reading;
};

HisChanges::Book* HisChanges::book()
{
    const uint64_t project = project_();
    if (!project) return nullptr;
    const auto [at, isNew] = books_.try_emplace(project);
    if (isNew && books_.size() > kBooks) books_.erase(books_.begin()->first == project ? std::next(books_.begin()) : books_.begin());
    if (isNew && wroteBefore_ && hasRows()) at->second.begin = Mark{ host::historyPoint(), host::secondNow() };
    return &at->second;
}

void HisChanges::noteRounds(Book& b, const Rounds& rounds)
{
    for (auto r = rounds.all().rbegin(); r != rounds.all().rend(); ++r) {
        if (r->project != project_()) continue;
        if (b.rounds.contains(r->id)) break;
        b.rounds[r->id] = { host::historyPoint(), host::secondNow() };
    }
}

void HisChanges::heard(const Rounds& rounds)
{
    Book* const b = book();
    if (!b || !host::changesMissing().empty()) return;
    b->rows.learn(kFewRows);
    noteRounds(*b, rounds);
}

std::shared_ptr<HisChanges::Telling> HisChanges::tell(const Rounds& rounds, uint32_t process, const std::string& since, size_t most)
{
    Book* const b = book();
    if (!b) return nullptr;
    noteRounds(*b, rounds);
    auto t = std::make_shared<Telling>();
    t->project = project_();
    t->most = most;
    if (since == "open") {
        if (b->begin) t->since = *b->begin;
        return t;
    }
    const Round* found = nullptr;
    int best = 0;                               // its own round that is over, its own, anybody's
    for (const Round& r : rounds.all()) {
        if (r.project != t->project || !b->rounds.contains(r.id)) continue;
        const int fits = !since.empty() ? (idOf(r) == since) * 3 : r.client.process != process ? 1 : r.open ? 2 : 3;
        if (fits && fits >= best) found = &r, best = fits;
    }
    if (found) t->round = idOf(*found), t->since = b->rounds.at(found->id);
    else if (!since.empty()) t->round = "?";
    else if (b->begin) t->since = *b->begin;
    return t;
}

std::optional<Json> HisChanges::turn(Telling& t)
{
    if (t.round == "?") return Json::object().set("state", "no_round");
    Book* const b = book();
    if (!b || project_() != t.project) return Json::object().set("state", "other_project");
    if (!t.reading) {
        t.reading = b->rows.begin(t.since.point);
        return std::nullopt;
    }
    if (!b->rows.turn(*t.reading)) return std::nullopt;

    const int now = host::secondNow();
    Json untold = Json::array();
    Json j = Json::object().set("since", t.round.empty() ? "open" : t.round);
    if (!t.round.empty()) j.set("from", timeText(t.since.second));
    setChanges(j, "changes", tellChanges(changeLines(b->rows.rows(host::History::Mixer, *t.reading), b->rows.rows(host::History::Edit, *t.reading), now), now, t.most));

    if (!t.reading->mixer) untold.push("faders, sends and inserts: Cubase's MixConsole History could not be read");
    if (!t.reading->edit) untold.push("tracks, parts, notes and automation: Cubase's Edit History could not be read");
    if (t.round.empty() && b->begin) untold.push("everything before " + timeText(b->begin->second) + ": Cunductor was loaded anew then and cannot tell your changes from theirs");
    if (!untold.items().empty()) j.set("not_told", std::move(untold));
    return j;
}

void HisChanges::projectChanged() { book(); }      // what he does from now on is his, whatever was before

} // namespace cunductor::requests
