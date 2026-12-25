// The rules of putting a task back.
#include "check.h"
#include "script_step.h"

namespace cunductor::edit::test {
namespace {

void reverseOrder()
{
    Rig rig;
    const auto all = scripts({ "a", "b", "c" });
    rig.propose(all);
    rig.apply();
    CHECK(rig.putBack() == Refusal::None);
    CHECK(rig.log == "checkBack:c back:c readBack:c checkBack:b back:b readBack:b checkBack:a back:a readBack:a ");
    const Receipt r = rig.get();
    CHECK(r.state == State::PutBack && !r.canPutBack() && r.putBackDoneMs != 0);
    CHECK(rig.book.putBack(rig.id) == Refusal::NotApplied);
}

void onlyWhatIsStillAsWeLeftIt()
{
    Rig rig;
    auto all = scripts({ "a", "b", "c" });
    rig.propose(all);
    rig.apply();
    all[1]->goBack = { Check::Verdict::Refuse, Refusal::ValueChanged, "renamed since" };
    rig.putBack();
    CHECK(all[0]->putBack == 1 && all[1]->putBack == 0 && all[2]->putBack == 1);
    Receipt r = rig.get();
    CHECK(r.state == State::PutBack && r.canPutBack());
    CHECK(r.steps[1].back.result == Result::None && r.steps[1].back.refusal == Refusal::ValueChanged);
    CHECK(r.steps[1].back.detail == "renamed since" && r.shown.steps[1].what.target[0] == "b");
    CHECK(r.steps[0].back.result == Result::Applied && r.steps[2].back.result == Result::Applied);

    all[1]->goBack = { Check::Verdict::Go, Refusal::None, {} };  // he asks again after renaming it back
    CHECK(rig.putBack() == Refusal::None);
    CHECK(rig.log == "checkBack:b back:b readBack:b ");
    CHECK(rig.get().steps[1].back.result == Result::Applied && !rig.get().canPutBack());

    Rig gone;  // somebody has removed it already
    auto one = scripts({ "a" });
    gone.propose(one);
    gone.apply();
    one[0]->goBack = { Check::Verdict::Nothing, Refusal::None, {} };
    gone.putBack();
    CHECK(one[0]->putBack == 0 && gone.get().steps[0].back.result == Result::NothingThere);
    CHECK(gone.get().state == State::PutBack && !gone.get().canPutBack());

    Rig partly;
    auto two = scripts({ "a" });
    two[0]->goBack = { Check::Verdict::Go, Refusal::None, "1 note changed since and stays" };
    two[0]->readsBack = Result::Partly;
    partly.propose(two);
    partly.apply();
    partly.putBack();
    CHECK(partly.get().steps[0].back.result == Result::Partly && partly.get().steps[0].inPlace());
    CHECK(partly.get().steps[0].back.detail == "1 note changed since and stays");
}

void whatStaysHoldsWhatItIsBuiltOn()
{
    Rig rig;
    std::vector all{ script("track"), script("part", { 0 }), script("notes", { 1 }), script("volume") };
    rig.propose(all);
    rig.apply();
    all[2]->goBack = { Check::Verdict::Refuse, Refusal::ValueChanged, {} };
    rig.putBack();
    CHECK(all[3]->putBack == 1 && all[2]->putBack == 0 && all[1]->putBack == 0 && all[0]->putBack == 0);
    const Receipt r = rig.get();
    CHECK(r.steps[1].back.refusal == Refusal::Needed && r.steps[1].back.detail == "\"notes\" stays");
    CHECK(r.steps[0].back.refusal == Refusal::Needed && r.steps[0].back.detail == "\"part\" stays");

    Rig kept;  // a step that cannot be put back holds what it needs as well
    std::vector two{ script("track"), script("freeze", { 0 }) };
    two[1]->what.canPutBack = false;
    kept.propose(two);
    CHECK(!kept.get().shown.steps[1].what.canPutBack);
    kept.apply();
    CHECK(kept.get().canPutBack());  // asking is allowed; the answer says why everything stays
    kept.putBack();
    CHECK(two[1]->putBack == 0 && two[0]->putBack == 0);
    CHECK(kept.get().steps[1].back.refusal == Refusal::CannotPutBack);
    CHECK(kept.get().steps[0].back.refusal == Refusal::Needed);
    CHECK(kept.get().state == State::PutBack && kept.get().canPutBack());  // over, though nothing was written

    Rig never;  // a step that was never written holds nothing
    std::vector three{ script("track"), script("notes", { 0 }) };
    three[1]->writes = { Progress::Status::Nothing, {} };
    never.propose(three);
    never.apply();
    never.putBack();
    CHECK(three[0]->putBack == 1 && three[1]->putBack == 0);
}

void afterAFailure()
{
    Rig rig;  // only the done part, the unconfirmed step included
    auto all = scripts({ "a", "b", "c" });
    all[1]->reads = Result::NotConfirmed;
    rig.propose(all);
    rig.apply();
    CHECK(rig.get().canPutBack());
    rig.putBack();
    CHECK(rig.log == "checkBack:b back:b readBack:b checkBack:a back:a readBack:a ");
    CHECK(rig.get().state == State::PutBack && all[2]->putBack == 0);
}

void whenPuttingBackFails()
{
    Rig rig;  // the others go on, what the failed one needs stays
    std::vector all{ script("volume"), script("track"), script("notes", { 1 }) };
    all[2]->readsBack = Result::NotConfirmed;
    rig.propose(all);
    rig.apply();
    rig.putBack();
    CHECK(all[2]->putBack == 1 && all[1]->putBack == 0 && all[0]->putBack == 1);
    CHECK(rig.get().steps[2].back.result == Result::NotConfirmed);
    for (int i = 0; i < 3; ++i) CHECK(!rig.book.pump());
    CHECK(all[2]->putBack == 1);  // not tried again by itself

    Rig nothing;
    auto two = scripts({ "a", "b" });
    two[1]->writesBack = { Progress::Status::Nothing, "the track is frozen" };
    nothing.propose(two);
    nothing.apply();
    nothing.putBack();
    CHECK(nothing.get().steps[1].back.refusal == Refusal::StepRefused);
    CHECK(nothing.get().steps[1].back.detail == "the track is frozen" && two[0]->putBack == 1);

    Rig endless;  // something may still be going on: nothing more is written
    auto three = scripts({ "a", "b" });
    three[1]->limits.timeLimitMs = 5000;
    endless.propose(three);
    endless.apply();
    three[1]->turns = -1;
    endless.putBack();
    CHECK(endless.get().steps[1].back.result == Result::Unknown && three[0]->putBack == 0);
    CHECK(!endless.book.busy() && endless.get().state == State::PutBack);

    Rig turns;  // a put back that takes turns
    auto four = scripts({ "a", "b" });
    turns.propose(four);
    turns.apply();
    four[1]->turns = 3;
    CHECK(turns.putBack() == Refusal::None);
    CHECK(four[1]->resumed == 3 && four[0]->putBack == 1 && !turns.get().canPutBack());
}

// One click for all tasks of a round.
void severalInOneGo()
{
    const auto three = [](Rig& rig, std::vector<std::shared_ptr<Script>>& all) {
        std::vector<std::string> ids;
        for (const char* name : { "a", "b", "c" }) {
            all.push_back(script(name));
            all.back()->limits.settleMs = 100;
            rig.propose({ all.back() });
            rig.apply();
            ids.insert(ids.begin(), rig.id);
        }
        rig.log.clear();
        return ids;
    };
    Rig rig;
    std::vector<std::shared_ptr<Script>> all;
    const auto ids = three(rig, all);
    CHECK(rig.book.putBack(ids) == Refusal::None && rig.book.putBack(ids) == Refusal::Busy);
    CHECK(rig.propose(scripts({ "d" })).refusal == Refusal::Busy);
    run(rig.book, rig.host);
    CHECK(rig.log == "checkBack:c back:c readBack:c checkBack:b back:b readBack:b checkBack:a back:a readBack:a ");
    for (const std::string& id : ids) CHECK(rig.book.receipt(id)->state == State::PutBack && !rig.book.receipt(id)->canPutBack());
    CHECK(rig.book.putBack(ids) == Refusal::NotApplied);

    Rig stopped;                            // Stop: the one that is on its way ends, the others stay
    std::vector<std::shared_ptr<Script>> some;
    const auto those = three(stopped, some);
    stopped.book.putBack(those);
    CHECK(stopped.book.windUp());
    run(stopped.book, stopped.host);
    CHECK(some[2]->putBack == 1 && some[1]->putBack == 0 && some[0]->putBack == 0 && !stopped.book.busy());

    Rig away;                               // another project ends it as well
    std::vector<std::shared_ptr<Script>> others;
    const auto old = three(away, others);
    away.book.putBack(old);
    away.host.project = 2;
    run(away.book, away.host);
    CHECK(others[1]->putBack == 0 && !away.book.busy() && away.book.putBack(old) == Refusal::OtherProject);
    CHECK(away.book.putBack(std::vector<std::string>{ "nothing" }) == Refusal::UnknownId);
}

}  // namespace

void putBackTests()
{
    reverseOrder();
    onlyWhatIsStillAsWeLeftIt();
    whatStaysHoldsWhatItIsBuiltOn();
    afterAFailure();
    whenPuttingBackFails();
    severalInOneGo();
}

}  // namespace cunductor::edit::test
