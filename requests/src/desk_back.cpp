// A round goes back for a client: what it is told, and what of his goes too when he has agreed.
#include <algorithm>

#include "cunductor/texts.h"
#include "desk.h"

namespace cunductor::requests {

// "Unmute Event (28)": one name for all rows of it.
std::vector<std::string> folded(const std::vector<std::string>& titles)
{
    std::vector<std::pair<std::string, int>> each;
    for (const std::string& t : titles) {
        const auto at = std::find_if(each.begin(), each.end(), [&](const auto& e) { return e.first == t; });
        if (at == each.end()) each.push_back({ t, 1 });
        else ++at->second;
    }
    std::vector<std::string> all;
    for (const auto& [t, n] : each) all.push_back(n > 1 ? t + " (" + std::to_string(n) + ')' : t);
    return all;
}

Json Desk::wouldStay(uint64_t round)
{
    const std::vector<edit::TaskBook::Stays> stays = book_.wouldStay(goingBack(round, true).tasks);
    Json all = Json::array();
    for (const Round& r : rounds_.all())
        eachChange(r.id, [&](const Kept& k, const edit::Receipt& task, size_t i, int64_t number) {
            const auto at = std::find_if(stays.begin(), stays.end(), [&](const auto& s) { return s.id == k.id && s.step == i; });
            if (at == stays.end()) return;
            Json line = Json::object().set("round", "r" + std::to_string(r.id)).set("change", number);
            if (const Words& what = task.shown.steps[i].what.title; !what.empty()) line.set("what", what.en());
            all.push(line.set("why", at->why.en()));
        });
    return all;
}

std::optional<Json> Desk::goBack(const Client& c, const std::string& round, Agreed agreed)
{
    if (!agreed.any()) agreed.everything = !out_.watchesHim();
    for (const Kept& k : kept_)             // he may have changed it since the client read it
        if (const Round* r = rounds_.find(k.round); r && idOf(*r) == round) look(k);
    for (const RoundState& s : told()) {
        if (idOf(*s.round) != round) continue;
        if (s.ended) return notTaken("project_closed", "The project was closed and opened again since this round, and Cubase's Undo ended with that.");
        if (auto why = occupied()) return why;
        if (!rounds_.mayChange(c.process)) return notAllowed(c, say("Put back: {0}", s.round->title).shown());
        const uint64_t id = s.round->id;
        for (const Kept& k : kept_)
            if (k.round == id) look(k);         // what a newer round had replaced is there again when that one has gone back
        int64_t last = 0;
        eachChange(id, [&](const Kept&, const edit::Receipt&, size_t, int64_t number) { last = number; });
        for (const int64_t n : agreed.changes)
            if (n < 1 || n > last) return notTaken("no_such_change", "The round has the changes 1 to " + std::to_string(last) + '.');
        if (const GoesBack back = agreed.any() ? GoesBack() : goingBack(id); !back.inTheWay.empty()) {
            Json j = notTaken("not_on_top", "Something else came after it in Cubase.").set("row", back.inTheWay), rows = Json::array();
            for (const std::string& title : folded(back.his)) rows.push(title);
            return rows.items().size() > 1 ? j.set("rows", std::move(rows)) : j;
        }
        if (Json stays = agreed.everything ? wouldStay(id) : Json::array(); !stays.items().empty())
            return notTaken("some_stays", "Cubase's Undo does not reach all of it any more.").set("stays", std::move(stays));
        beginBack(id, true, std::move(agreed));
        return backResult(round);
    }
    return std::nullopt;
}

std::optional<Json> Desk::backResult(const std::string& round)
{
    for (const RoundState& s : here()) {
        if (idOf(*s.round) != round) continue;
        const uint64_t id = s.round->id;
        const bool on = s.goesBack;
        if (!on && !s.backRefused.empty()) {
            Json j = notTaken(backReason_, s.backRefused.en());
            return backRow_.empty() ? j : j.set("row", backRow_);
        }
        std::vector<uint64_t> went = { id };
        for (const Round& r : rounds_.all())
            if (r.id != id && (on ? std::find(back_.begin(), back_.end(), r.id) != back_.end() : r.wentWith == id)) went.push_back(r.id);
        Json with = Json::array();
        for (size_t i = 1; i < went.size(); ++i) with.push("r" + std::to_string(went[i]));
        Json j = Json::object().set("state", codeOf(outcomeOf(s))).set("over", !on).set("round", round).set("with", std::move(with));
        if (on) return waitingFor_.empty() ? j : j.set("waiting_for", waitingFor_.en());

        int64_t back = 0;
        Json held = Json::array(), overwrote = Json::array(), remarks = Json::array();
        for (const uint64_t r : went)
            eachChange(r, [&](const Kept& k, const edit::Receipt& task, size_t i, int64_t number) {
                const edit::StepRecord& step = task.steps[i];
                if (step.keeps) return;
                back += !step.inPlace();
                const bool over = tookHis(step);
                const bool remark = !step.inPlace() && !over && !step.back.detail.empty();
                if (!step.inPlace() && !over && !remark) return;
                Json line = Json::object().set("round", "r" + std::to_string(r)).set("change", number);
                const Json result = taskResult(task, k.cause, {})["steps"].items()[i];
                for (const Json::Member& m : result.members())
                    if (m.first != "step" && m.first != "old_curve" && m.first != "new_curve") line.set(m.first, m.second);
                if (step.inPlace() && step.back.result == edit::Result::Partly) line.set("partly", true);
                (remark ? remarks : step.inPlace() ? held : overwrote).push(std::move(line));
            });
        if (!remarks.items().empty()) j.set("remarks", std::move(remarks));
        if (!s.alsoGone.empty()) {
            Json gone = Json::array();
            for (const Words& what : s.alsoGone) gone.push(what.en());
            j.set("went_too", std::move(gone));
        }
        return j.set("went_back", back).set("held_back", std::move(held)).set("overwrote", std::move(overwrote));
    }
    return std::nullopt;
}

void Desk::eachChange(uint64_t round, const std::function<void(const Kept& k, const edit::Receipt& r, size_t step, int64_t number)>& f) const
{
    int64_t number = 0;
    for (const Kept& k : kept_)
        if (const edit::Receipt* r = k.round == round ? receiptOf(k) : nullptr)
            for (size_t i = 0; i < r->steps.size(); ++i)
                if (r->steps[i].apply.result != edit::Result::None) f(k, *r, i, ++number);
}

std::map<std::string, std::vector<size_t>> Desk::agreedSteps() const
{
    std::map<std::string, std::vector<size_t>> steps;
    if (agreed_.everything) {
        for (const uint64_t round : back_) eachChange(round, [&](const Kept& k, const edit::Receipt&, size_t i, int64_t) { steps[k.id].push_back(i); });
        return steps;
    }
    eachChange(round_, [&](const Kept& k, const edit::Receipt&, size_t i, int64_t number) {
        if (std::find(agreed_.changes.begin(), agreed_.changes.end(), number) != agreed_.changes.end()) steps[k.id].push_back(i);
    });
    return steps;
}

} // namespace cunductor::requests
