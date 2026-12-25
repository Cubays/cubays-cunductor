// What the desk tells a client about the rounds before: enough to take a single change back by a new task.
#include "desk.h"

namespace cunductor::requests {
namespace {

constexpr size_t kRounds = 30;
constexpr size_t kShortSummary = 160;       // bytes, in the list
constexpr size_t kShortList = 200;          // bytes, of a list in a step

std::string shortened(const std::string& s)
{
    if (s.size() <= kShortSummary) return s;
    size_t end = kShortSummary;
    while (end && ((unsigned char)s[end] & 0xC0) == 0x80) --end;        // not inside a character
    return s.substr(0, end) + "...";
}

// As it was sent, so that it can be sent again. A long list is only counted: {"left_out":{"notes":32}}.
Json withoutLongLists(const Json& step)
{
    Json j = Json::object(), left = Json::object();
    for (const Json::Member& m : step.members()) {
        if (m.second.isArray() && m.second.dump().size() > kShortList) left.set(m.first, (int64_t)m.second.items().size());
        else j.set(m.first, m.second);
    }
    if (!left.members().empty()) j.set("left_out", std::move(left));
    return j;
}

} // namespace

Json Desk::lineFor(const RoundState& s) const
{
    Json j = Json::object().set("round", idOf(*s.round)).set("title", s.round->title).set("at", clockText(s.round->startedMs, out_.host.wallMs()))
        .set("client", s.round->client.name.empty() ? "An AI client" : s.round->client.name).set("state", codeOf(outcomeOf(s))).set("changes", (int64_t)changesIn(s));
    if (s.ended) j.set("project_closed", true);
    if (const Round* with = rounds_.find(s.round->wentWith)) j.set("went_with", idOf(*with));
    if (!s.backRefused.empty()) j.set("why", s.backRefused.en());          // it was to go back and did not begin
    if (!s.alsoGone.empty()) {
        Json gone = Json::array();
        for (const Words& what : s.alsoGone) gone.push(what.en());
        j.set("went_too", std::move(gone));
    }
    return j;
}

Json Desk::history()
{
    lookAgain(true);
    Json rounds = Json::array();
    size_t more = 0;
    for (const RoundState& s : told()) {
        if (rounds.items().size() == kRounds) {
            ++more;
            continue;
        }
        Json j = lineFor(s);
        if (!s.round->summary.empty()) j.set("summary", shortened(s.round->summary));
        rounds.push(std::move(j));
    }
    Json j = Json::object().set("rounds", std::move(rounds));
    if (more) j.set("more", (int64_t)more);
    return j;
}

Json Desk::changesOf(const RoundState& s, bool full, bool& oldIds)
{
    Json changes = Json::array();
    int64_t number = 0, all = 0;
    for (const Kept& k : kept_) {
        const edit::Receipt* task = k.round == s.round->id ? receiptOf(k) : nullptr;
        if (!task) continue;
        ++number;
        oldIds |= k.visit != out_.visit();
        const Json steps = taskResult(*task, k.cause, {})["steps"];
        for (size_t i = 0; i < task->steps.size(); ++i) {
            if (task->steps[i].apply.result == edit::Result::None) continue;
            Json change = Json::object().set("change", ++all);
            if (s.tasks.size() > 1) change.set("task", number);         // a "$name" is good within one
            if (i < k.asked.size()) change.set("asked", full ? k.asked[i] : withoutLongLists(k.asked[i]));
            const Json step = stepOf(k, *task, steps.items()[i], i);
            for (const Json::Member& m : step.members())
                if (m.first != "step") change.set(m.first, full || !m.second.isObject() ? m.second : withoutLongLists(m.second));     // a curve, his notes
            if (step["id"].isNull() && i < k.made.size() && !k.made[i].empty()) change.set("id_was", k.made[i]);     // later rounds name it
            changes.push(std::move(change));
        }
    }
    return changes;
}

std::optional<Json> Desk::history(const std::string& round, bool full)
{
    for (const Kept& k : kept_)
        if (const Round* r = rounds_.find(k.round); r && idOf(*r) == round) look(k);
    for (const RoundState& s : told()) {
        if (idOf(*s.round) != round) continue;
        Json j = lineFor(s);
        if (!s.round->summary.empty()) j.set("summary", s.round->summary);
        bool oldIds = false;
        Json changes = changesOf(s, full, oldIds);
        if (oldIds) j.set("ids_are_old", true);
        return j.set("changes", std::move(changes));
    }
    return std::nullopt;
}

} // namespace cunductor::requests
