// Size limits and what the window is told.
#include "check.h"
#include "script_step.h"

namespace cunductor::edit::test {
namespace {

void sizeLimits()
{
    const auto refused = [](const std::function<void(Task&)>& change, Refusal expected, int line) {
        Rig rig;
        auto one = scripts({ "a" });
        Task t = rig.task(one);
        change(t);
        const Proposed p = rig.book.propose(std::move(t));
        check(p.refusal == expected && p.id.empty(), "refused", __FILE__, line);
        check(expected != Refusal::TooManySteps && expected != Refusal::TextTooLong && expected != Refusal::TooMuch
                  ? true : !p.detail.empty(), "says which limit", __FILE__, line);
    };
    const auto taken = [](const std::function<void(Task&)>& change, int line) {
        Rig rig;
        auto one = scripts({ "a" });
        Task t = rig.task(one);
        change(t);
        check(rig.book.propose(std::move(t)).refusal == Refusal::None, "at the limit", __FILE__, line);
    };
    const auto grow = [](Task& t, size_t n) {
        while (t.steps.size() < n) t.steps.push_back(std::make_unique<ScriptStep>(script("x")));
    };
    const auto step = [](const std::function<void(Description&)>& change) {
        return [change](Task& t) {
            auto s = script("a");
            change(s->what);
            t.steps[0] = std::make_unique<ScriptStep>(s);
        };
    };
    taken([&](Task& t) { grow(t, kMaxSteps); }, __LINE__);
    refused([&](Task& t) { grow(t, kMaxSteps + 1); }, Refusal::TooManySteps, __LINE__);
    refused([](Task& t) { t.steps.clear(); }, Refusal::NoSteps, __LINE__);
    refused([](Task& t) { t.steps[0].reset(); }, Refusal::BadStep, __LINE__);
    taken([](Task& t) { t.title = std::string(kMaxTitle, 't'); }, __LINE__);
    refused([](Task& t) { t.title = std::string(kMaxTitle + 1, 't'); }, Refusal::TextTooLong, __LINE__);
    refused([](Task& t) { t.title.clear(); }, Refusal::BadStep, __LINE__);
    refused([](Task& t) { t.project = 0; }, Refusal::OtherProject, __LINE__);
    const std::string tooLong(kMaxStepText + 1, 'x');
    taken(step([](Description& d) { d.target = { std::string(kMaxStepText, 'x') }; }), __LINE__);
    refused(step([&](Description& d) { d.target = { "a", tooLong }; }), Refusal::TextTooLong, __LINE__);
    refused(step([&](Description& d) { d.noun = tooLong; }), Refusal::TextTooLong, __LINE__);
    refused(step([&](Description& d) { d.old.text = tooLong; }), Refusal::TextTooLong, __LINE__);
    refused(step([&](Description& d) { d.wanted.text = tooLong; }), Refusal::TextTooLong, __LINE__);
    refused(step([&](Description& d) { d.warning = tooLong; }), Refusal::TextTooLong, __LINE__);
    refused(step([](Description& d) { d.target.clear(); }), Refusal::BadStep, __LINE__);
    refused(step([](Description& d) { d.target.assign(kMaxTargetParts + 1, "x"); }), Refusal::BadStep, __LINE__);
    refused(step([](Description& d) { d.noun.clear(); }), Refusal::BadStep, __LINE__);
    refused(step([](Description& d) { d.count = 0; }), Refusal::BadStep, __LINE__);
    refused(step([](Description& d) { d.needs = { 0 }; }), Refusal::BadStep, __LINE__);
    taken(step([](Description& d) { d.count = static_cast<int32_t>(kMaxCount); }), __LINE__);
    refused(step([](Description& d) { d.count = static_cast<int32_t>(kMaxCount) + 1; }), Refusal::TooMuch, __LINE__);
}

void summary()
{
    Rig rig;
    auto all = scripts({ "new", "notes", "old", "drums", "more" });
    all[1]->what.noun = "note";
    all[1]->what.count = 46;
    all[2]->what.action = Action::Delete;  // listed whether or not the step says it replaces
    all[3]->what.action = Action::Change;
    all[3]->what.noun = "volume";
    all[3]->what.replaces = true;
    all[4]->what.noun = "note";
    all[4]->what.count = 4;
    rig.propose(all);
    const Summary s = rig.get().shown;
    CHECK(s.title == "A task" && s.steps.size() == 5);
    CHECK(s.tallies.size() == 4);
    CHECK(s.tallies[0].action == Action::Create && s.tallies[0].noun == "track" && s.tallies[0].count == 1);
    CHECK(s.tallies[1].noun == "note" && s.tallies[1].count == 50);
    CHECK(s.tallies[2].action == Action::Delete && s.tallies[2].noun == "track" && s.tallies[2].count == 1);
    CHECK(s.tallies[3].noun == "volume" && s.tallies[3].action == Action::Change);
    CHECK((s.destructive == std::vector<size_t>{ 2, 3 }));
    CHECK(s.steps[2].destructive && s.steps[3].destructive && !s.steps[1].destructive);
}

}  // namespace

void limitTests()
{
    sizeLimits();
    summary();
}

}  // namespace cunductor::edit::test
