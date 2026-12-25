#include "changes_watch.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include "changes_lines.h"
#include "round_view.h"

namespace cunductor::requests {
namespace {

constexpr size_t kBooks = 8;                    // projects
constexpr size_t kFewRows = 64;                 // looked through after each answer for new ones of ours
constexpr int kFirstMs = 1'000;                 // after its first answer a client asks for more, and that comes first
constexpr int kOverMs = 2'500;                  // what we have written has settled by then
constexpr int kTurnMs = 60;                     // between two turns of a pass nobody waits for
constexpr int kBusyMs = 1'000;
constexpr int64_t kPassAgainMs = 30'000;
constexpr int64_t kCountAgainMs = 2'000;         // or a hundred times as long as it took

bool hasRows()
{
    const auto any = [](host::History which) { const auto rows = host::changeRows(which, {}, 1); return !rows || !rows->empty(); };
    return any(host::History::Mixer) || any(host::History::Edit);
}

} // namespace

// One question of a client on its way.
class ChangeWatch::Telling {
public:
    std::string round;                          // "" = since the project was opened, "?" = no such round
    Mark since;
    uint32_t process = 0;
    uint64_t project = 0;
    size_t most = 0;
    bool began = false;
    std::optional<HistoryRows::Reading> reading;
};

void ChangeWatch::setOn(bool on)
{
    if (on == std::exchange(on_, on)) return;
    for (auto& [id, b] : books_) {
        b.values = WatchedValues(out_.steadyMs);
        b.wanted = b.passed = false;
        for (auto& [round, m] : b.rounds) m.values = 0;
        for (auto& [process, c] : b.clients) c.since.values = 0;
        if (b.begin) b.begin->values = 0;
    }
}

ChangeWatch::Book* ChangeWatch::book()
{
    const uint64_t project = out_.project();
    if (!project) return nullptr;
    const auto [at, isNew] = books_.try_emplace(project, out_.steadyMs);
    if (isNew && books_.size() > kBooks) books_.erase(books_.begin()->first == project ? std::next(books_.begin()) : books_.begin());
    if (isNew && out_.wroteBefore && hasRows()) at->second.begin = mark(at->second);
    return &at->second;
}

ChangeWatch::Mark ChangeWatch::mark(const Book& b) const { return { host::historyPoint(), b.values.changes().size(), host::secondNow(), out_.steadyMs() }; }

void ChangeWatch::noteRounds(Book& b, const Rounds& rounds)
{
    for (auto r = rounds.all().rbegin(); r != rounds.all().rend(); ++r) {
        if (r->project != out_.project()) continue;
        if (b.rounds.contains(r->id)) break;
        b.rounds[r->id] = mark(b);
    }
}

void ChangeWatch::want(Book& b, int ms)
{
    b.wanted = true;
    out_.callMeIn(ms);
}

int ChangeWatch::heard(const Rounds& rounds, uint32_t process, bool over)
{
    Book* const b = book();
    if (!b || !host::changesMissing().empty()) return 0;
    b->rows.learn(kFewRows);
    noteRounds(*b, rounds);
    const auto [at, isNew] = b->clients.try_emplace(process);
    Count& c = at->second;
    if (isNew) c.since = mark(*b);
    if (!on_) return 0;
    const int64_t now = out_.steadyMs();
    if (over) want(*b, kOverMs);
    else if (!b->wanted && (!b->passed || now - b->values.passedMs() > kPassAgainMs)) want(*b, b->passed ? kTurnMs : kFirstMs);
    if (!c.reading) {
        if (now < c.nextMs) return c.count;
        if (out_.mayRead()) b->values.peek();       // he muted a track and wrote: the first answer says it
        const auto start = std::chrono::steady_clock::now();
        c.reading = b->rows.begin(c.since.point);
        c.listMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    }
    if (!b->rows.turn(*c.reading)) return c.count;
    c.count = (int)lines(*b, *c.reading, c.since).size();
    c.reading.reset();
    c.nextMs = now + std::max(kCountAgainMs, (int64_t)(100 * c.listMs));
    return c.count;
}

std::shared_ptr<ChangeWatch::Telling> ChangeWatch::tell(const Rounds& rounds, uint32_t process, const std::string& since, size_t most)
{
    Book* const b = book();
    if (!b) return nullptr;
    noteRounds(*b, rounds);
    auto t = std::make_shared<Telling>();
    t->process = process;
    t->project = out_.project();
    t->most = most;
    if (since == "open") {
        if (b->begin) t->since = *b->begin;
        return t;
    }
    const Round* found = nullptr;
    int best = 0;                               // his own round that is over, his own, anybody's
    for (const Round& r : rounds.all()) {
        if (r.project != t->project || !b->rounds.contains(r.id)) continue;
        const int fits = !since.empty() ? (idOf(r) == since) * 3 : r.client.process != process ? 1 : r.open ? 2 : 3;
        if (fits && fits >= best) found = &r, best = fits;
    }
    if (found) t->round = idOf(*found), t->since = b->rounds.at(found->id);
    else if (!since.empty()) t->round = "?";
    else if (b->begin) t->since = *b->begin;
    if (const auto c = b->clients.find(process); found && since.empty() && c != b->clients.end() && c->second.count > 0 && c->second.since.ms < t->since.ms) t->since = c->second.since;
    return t;
}

std::optional<Json> ChangeWatch::turn(Telling& t)
{
    if (t.round == "?") return Json::object().set("state", "no_round");
    Book* const b = book();
    if (!b || out_.project() != t.project) return Json::object().set("state", "other_project");
    if (!std::exchange(t.began, true) && on_) b->values.begin();
    if (!t.reading) {
        if (on_ && !b->values.turn()) return std::nullopt;
        b->passed = on_;
        t.reading = b->rows.begin(t.since.point);
        return std::nullopt;
    }
    if (!b->rows.turn(*t.reading)) return std::nullopt;

    std::vector<Json> all = lines(*b, *t.reading, t.since);
    Json changes = Json::array(), untold = Json::array();
    for (size_t i = all.size(); i-- > 0 && changes.items().size() < t.most;) changes.push(std::move(all[i]));
    Json j = Json::object().set("since", t.round.empty() ? "open" : t.round);
    if (!t.round.empty()) j.set("from", timeText(t.since.second));
    j.set("changes", std::move(changes));
    if (all.size() > t.most) j.set("more", (int64_t)(all.size() - t.most));

    if (!t.reading->mixer) untold.push("faders, sends and inserts: Cubase's MixConsole History could not be read");
    if (!t.reading->edit) untold.push("tracks, parts, notes and automation: Cubase's Edit History could not be read");
    if (t.round.empty() && b->begin) untold.push("everything before " + timeText(b->begin->second) + ": Cunductor was loaded anew then and cannot tell your changes from theirs");
    else if (!on_) untold.push("mutes, solos, MIDI faders and outputs, expression maps, instruments and their sounds: the user does not want them watched");
    else if (const auto known = b->values.since(); t.round.empty() || (known && *known > t.since.second))
        untold.push("mutes, solos, MIDI faders and outputs, expression maps, instruments and their sounds before " + timeText(known.value_or(0)));
    if (b->values.waited()) untold.push("sounds of instruments: not compared while Cubase plays");
    for (const std::string& s : b->values.untold()) untold.push("the sound of " + s);
    if (!untold.items().empty()) j.set("not_told", std::move(untold));

    Count& c = b->clients[t.process];           // it knows them now
    c = {};
    c.since = mark(*b);
    c.nextMs = out_.steadyMs() + kCountAgainMs;
    return j;
}

std::vector<Json> ChangeWatch::lines(const Book& b, const HistoryRows::Reading& r, const Mark& since)
{
    const std::vector<ValueChange>& values = b.values.changes();
    return changeLines({ b.rows.rows(host::History::Mixer, r), b.rows.rows(host::History::Edit, r), { values.begin() + (ptrdiff_t)std::min(since.values, values.size()), values.end() } }, host::secondNow());
}

void ChangeWatch::tick()
{
    Book* const b = book();
    if (!b || !b->wanted) return;
    if (!out_.mayRead()) return out_.callMeIn(kBusyMs);
    if (!b->values.passing()) b->values.begin();
    if (!b->values.turn()) return out_.callMeIn(kTurnMs);
    b->wanted = false;
    b->passed = true;
}

// What was on its way in the other project begins again when a client is heard.
void ChangeWatch::projectChanged()
{
    for (auto& [id, b] : books_) {
        b.wanted = false;
        for (auto& [process, c] : b.clients) c.reading.reset();
    }
    book();                                                     // what he does from now on is his, whatever was before
}

void ChangeWatch::before(const host::Own& own)
{
    Book* const b = book();
    if (!b) return;
    if (on_) b->values.before(own);
    b->rows.before(own);
}

void ChangeWatch::after(const host::Own& own)
{
    Book* const b = book();
    if (!b) return;
    if (on_) b->values.after(own);
    b->rows.after(own);
}

} // namespace cunductor::requests
