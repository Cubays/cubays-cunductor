// "task": checks the steps and carries them out.     args {"key":"..","client":"..","title":"..","steps":[{"kind":..},..]}
//                       or, after it was refused as read only, {"key":"..","client":".."}
// "task_status", "task_stop":                        args {"id":".."}      or      {"key":".."}
// The reply is a taskResult, or notTaken.
#include <chrono>
#include <utility>

#include "cunductor/host.h"
#include "cunductor/clean_text.h"
#include "desk_live.h"
#include "list.h"
#include "sounds.h"
#include "steps/list.h"

namespace cunductor::requests {
namespace {

constexpr auto kSlice = std::chrono::milliseconds(8);      // of one UI turn, see host's reads

// FNV-1a over what was asked, without who and under which name.
uint64_t contentOf(const Json& args)
{
    uint64_t h = 14695981039346656037ull;
    for (const char* part : { "title", "steps" })
        for (const char c : args[part].dump() + '\n') h = (h ^ (unsigned char)c) * 1099511628211ull;
    return h;
}

// The last task that was checked and not begun because it is read only. When he has allowed the round its key is enough: the
// client need not write a long list of notes twice.
struct Refused {
    uint32_t process = 0;
    Json args;
} g_refused;

struct Making {
    Json args;
    Ask ask;
    TaskDraft draft;
    size_t next = 0;
    uint64_t visit = 0;
    bool filesAsked = false;

    // The sounds the steps name are found and their files read, in the background. False = not yet.
    bool soundsAtHand()
    {
        std::vector<uint64_t> numbers;
        for (const Json& s : args["steps"].items())
            if (const auto n = soundNumber(s["sound"].str())) numbers.push_back(*n);
        if (numbers.empty()) return true;
        if (!soundsRead()) return false;
        if (!std::exchange(filesAsked, true)) readSoundFiles(std::move(numbers));
        return soundFilesRead();
    }

    std::optional<Reply> turn()
    {
        Desk* desk = liveDesk();
        if (!desk) return Reply::refused(code::stopping);
        const Json& steps = args["steps"];
        if (!next) {
            if (auto same = desk->known(ask.key, ask.content)) return Reply::good(std::move(*same));
            if (auto why = desk->occupied()) return Reply::good(std::move(*why));
            if (steps.items().size() > edit::kMaxSteps)
                return Reply::good(notTaken("too_many_steps", "A task has at most " + std::to_string(edit::kMaxSteps) + " steps. Send the rest as a second task."));
            ask.task.project = host::project();
            visit = host::visit();
            if (!ask.task.project) return Reply::good(notTaken("no_project", "No project is active in this Cubase, or it is just opening one."));
        } else if (ask.task.project != host::project() || visit != host::visit()) {
            return Reply::refused(code::changing);
        }
        if (!next && !soundsAtHand()) return std::nullopt;
        for (const auto from = std::chrono::steady_clock::now(); next < steps.items().size(); ++next) {
            if (std::chrono::steady_clock::now() - from > kSlice) return std::nullopt;
            if (auto no = addStep(ask, draft, steps.items()[next], next)) return Reply::good(std::move(*no));
        }
        if (auto done = nothingToDo(ask)) return Reply::good(std::move(*done));
        const uint32_t process = ask.client.process;
        Json result = desk->propose(std::move(ask));
        if (result["reason"].str() == "read_only") g_refused = { process, std::move(args) };
        return Reply::good(std::move(result));
    }
};

Work byName(const Request& r, std::optional<Json> (Desk::*what)(const std::string&, const std::string&))
{
    return [id = r.args["id"].str(), key = r.args["key"].str(), what]() -> std::optional<Reply> {
        Desk* desk = liveDesk();
        if (!desk) return Reply::refused(code::stopping);
        auto found = (desk->*what)(id, key);
        return Reply::good(found ? std::move(*found) : notTaken("unknown_task", "There is no task with that id or key."));
    };
}

} // namespace

std::optional<Json> addStep(Ask& ask, TaskDraft& draft, const Json& step, size_t number)
{
    draft.step = ask.task.steps.size();
    std::set<std::string> claims = draft.claims();
    draft.touched();
    MadeStep made = makeStep(step, draft);
    const auto touched = draft.touched();
    if (!made.step) {
        // Cubase would do nothing either: the step is named and the others run.
        if (std::string_view(made.reason) == "no_change") {
            draft.claimsAs(std::move(claims));
            ask.passed.push_back(alreadySo(number, made.why));
            return std::nullopt;
        }
        Json no = notTaken(made.reason, made.why, number);
        if (made.choices.isArray()) no.set("choices", std::move(made.choices));
        return no;
    }
    std::vector<MadeStep> all = std::move(made.rest);
    all.insert(all.begin(), std::move(made));
    for (MadeStep& one : all) {
        const auto own = touched.upper_bound(ask.task.steps.size());        // one without has those of the step it goes with
        ask.touched.push_back(own == touched.begin() ? std::vector<std::function<void(host::Marked&)>>() : std::prev(own)->second);
        ask.numbers.push_back(number);
        ask.task.steps.push_back(std::move(one.step));
        ask.asked.push_back(step);
        ask.open.push_back(std::move(one.open));
        ask.ids.push_back(std::move(one.id));
        ask.notes.push_back(std::move(one.notes));
        ask.found.push_back(std::move(one.found));
    }
    return std::nullopt;
}

std::optional<Json> nothingToDo(const Ask& ask)
{
    if (!ask.task.steps.empty() || ask.passed.empty()) return std::nullopt;
    Json steps = Json::array();
    for (const Json& s : ask.passed) steps.push(s);
    return Json::object().set("title", ask.task.title).set("state", "done").set("over", true).set("steps", std::move(steps));
}

Work task(const Request& r)
{
    auto m = std::make_shared<Making>();            // a Work is copyable, a step is not
    m->args = r.args;
    if (!r.args["steps"].isArray()) {
        if (g_refused.process != r.process || g_refused.args["key"].str() != r.args["key"].str())
            return inOneTurn(Reply::good(notTaken("no_steps", "There are no steps, and no refused task has this key.")));
        m->args = g_refused.args;
    }
    m->ask.key = r.args["key"].str();
    m->ask.client = { r.process, r.args["client"].str() };
    m->ask.content = contentOf(m->args);   // display text does not change the identity of a retry
    m->ask.hint = panel::cleanText(m->args["hint"].str(), 64);
    m->ask.task.title = m->args["title"].str();
    if (m->ask.key.empty() || m->ask.key.size() > 200) return inOneTurn(Reply::refused(code::badRequest));
    return [m] { return m->turn(); };
}

Work taskStatus(const Request& r) { return byName(r, &Desk::status); }
Work taskStop(const Request& r) { return byName(r, &Desk::stop); }

} // namespace cunductor::requests
