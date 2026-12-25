// Steps that are written as one, and what the book sees of a task that is over.
#include "check.h"
#include "script_step.h"

namespace cunductor::edit::test {
namespace {

struct Batched : Rig {
    std::shared_ptr<FakeBatch> batch = std::make_shared<FakeBatch>(&log, host);
    std::shared_ptr<Script> in(const std::string& name, std::vector<size_t> needs = {})
    {
        auto s = script(name, std::move(needs));
        s->batch = batch;
        s->limits.settleMs = 100;
        return s;
    }
    std::string step(size_t i, bool back = false)
    {
        const StepRecord r = get().steps[i];
        const Attempt& a = back ? r.back : r.apply;
        return std::to_string((int)a.result) + ' ' + describe(a.refusal).en() + ' ' + a.detail.en();
    }
};
constexpr char kOk[] = "1 ok ";

void allTogether()
{
    Batched rig;        // the volume in between does not split them: they run at the place of the first
    std::vector all{ rig.in("track"), script("volume", { 0 }), rig.in("part", { 0 }), rig.in("notes", { 2 }) };
    CHECK(rig.propose(all).refusal == Refusal::None);
    const Summary s = rig.get().shown;
    CHECK(!s.steps[0].checkedInPart && s.steps[1].checkedInPart && !s.steps[2].checkedInPart && !s.steps[3].checkedInPart);
    CHECK(rig.apply() == Refusal::None && rig.get().state == State::Done);
    CHECK(rig.log == "check:track check:volume check:part check:notes "
                     "check:track open write:track check:part write:part check:notes write:notes [A task] read:track read:part read:notes "
                     "check:volume write:volume read:volume ");

    rig.host.his("Move");
    CHECK(rig.putBack() == Refusal::None && rig.get().state == State::PutBack && !rig.get().canPutBack());
    CHECK(rig.log == "checkBack:volume back:volume readBack:volume checkBack:notes checkBack:part checkBack:track "
                     "open back:notes back:part back:track [Put back: A task] readBack:track readBack:part readBack:notes ");

    Batched one;        // nothing came after it: taken back as it was made
    std::vector two{ one.in("track"), one.in("part", { 0 }) };
    one.propose(two);
    one.apply();
    one.putBack();
    CHECK(one.log == "undo " && one.get().state == State::PutBack);
    CHECK(two[0]->putBack == 0 && !one.get().canPutBack() && one.host.undoneTo == 1);
}

// A deleted part comes back with the whole batch or not at all; the rest does not wait for it.
void onlyAsAWhole()
{
    for (const bool newest : { true, false }) {
        Batched rig;
        std::vector all{ rig.in("rename"), rig.in("delete") };
        all[1]->alone = false;
        rig.propose(all);
        rig.apply();
        if (!newest) rig.host.his("Move");
        rig.putBack();
        CHECK(rig.log == (newest ? "undo "
                                 : "checkBack:delete checkBack:rename checkOver:delete open back:rename [Put back: A task] readBack:rename "));
        CHECK(rig.get().canPutBack() == !newest && rig.step(0, true) == kOk);
        CHECK(newest || rig.step(1, true).find("only Cubase's own Undo") != std::string::npos);
    }
}

// What a step that stays is built on stays too.
void onlyAsAWholeOnAnother()
{
    Batched rig;
    std::vector all{ rig.in("rename"), rig.in("part"), rig.in("notes", { 1 }) };
    all[2]->alone = false;
    rig.propose(all);
    rig.apply();
    rig.host.his("Move");
    rig.putBack();
    CHECK(rig.log == "checkBack:notes checkBack:part checkBack:rename checkOver:notes open back:rename [Put back: A task] readBack:rename " && all[1]->putBack == 0);
    CHECK(rig.step(1, true).find("\"notes\" stays") != std::string::npos);
}

// What Cubase's Undo leaves behind is put right a moment later, the newest first, and only then the rest is looked at.
void settledAfterTheUndo()
{
    Batched rig;
    std::vector all{ script("volume"), rig.in("curve", { 0 }), rig.in("other curve") };
    int64_t undone = 0;
    std::vector<int64_t> at;
    for (auto& s : { all[1], all[2] }) s->settles = [&] { return at.push_back(rig.host.steady), true; };
    all[0]->inside = [&](const std::string& call) { if (call == "checkBack") undone = rig.host.steady; };
    rig.propose(all);
    rig.apply();
    const int64_t from = rig.host.steady;
    rig.putBack();
    CHECK(rig.log == "undo settled:other curve settled:curve checkBack:volume back:volume readBack:volume ");
    CHECK(at.size() == 2 && at[0] >= from + 100 && undone >= at[1] + 100 && rig.get().state == State::PutBack && !rig.get().canPutBack());

    // What did not come back is asked when that has settled, and it is told.
    Batched left;
    const auto track = left.in("track");
    int64_t set = 0, asked = 0;
    track->settles = [&] { return set = left.host.steady, true; };
    track->away = [&] { return asked = left.host.steady, Words("the mute did not come back"); };
    left.propose({ track });
    left.apply();
    left.putBack();
    CHECK(asked >= set + 100 && left.get().steps[0].back.detail == "the mute did not come back" && left.get().state == State::PutBack && !left.get().canPutBack());
}

void notNow()
{
    const auto done = [](Batched& rig) {
        rig.propose({ rig.in("track"), rig.in("part", { 0 }) });
        rig.apply();
        rig.log.clear();
    };
    Batched rig;
    done(rig);
    rig.host.notNow = 2;
    CHECK(rig.book.putBack(rig.id) == Refusal::None && rig.book.waitingFor() == "he types" && rig.book.pump() == kRetryMs);
    CHECK(rig.log == "later " && rig.get().state == State::PuttingBack && rig.book.busy());
    run(rig.book, rig.host);
    CHECK(rig.log == "later later undo ");
    CHECK(rig.get().state == State::PutBack && rig.book.waitingFor().empty() && !rig.get().canPutBack());

    Batched never;      // it stays, and he can try again
    done(never);
    never.host.notNow = 1000;
    const int64_t since = never.host.steady;
    never.putBack();
    CHECK(never.host.steady - since == kNotNowMs && never.get().steps[0].back.detail == "he types" && never.get().steps[0].back.refusal == Refusal::StepRefused);
    CHECK(!never.book.busy() && never.book.waitingFor().empty() && never.get().canPutBack() && never.log.find("open") == std::string::npos);
    never.host.notNow = 0;
    CHECK(never.putBack() == Refusal::None && never.get().state == State::PutBack);

    Batched left;       // he goes to another project meanwhile
    done(left);
    left.host.notNow = 1000;
    left.book.putBack(left.id);
    left.host.project = 2;
    left.log.clear();
    CHECK(!left.book.pump() && left.log.empty() && left.get().canPutBack() && left.host.undoneTo == 0);

    Batched ends;       // the mod is unloaded meanwhile
    done(ends);
    ends.host.notNow = 1000;
    ends.book.putBack(ends.id);
    CHECK(ends.book.windUp() && !ends.book.pump() && ends.host.undoneTo == 0 && ends.get().steps[0].inPlace());
}

// What one of them cannot do now is done again later with all of them, and nothing of it is open or there in between.
void againLater()
{
    Batched rig;
    std::vector all{ rig.in("track"), rig.in("load", { 0 }), rig.in("notes", { 0 }) };
    all[1]->notNow = 2;
    rig.propose(all);
    rig.log.clear();
    CHECK(rig.book.apply(rig.id) == Refusal::None);
    CHECK(rig.log == "check:track check:load check:notes check:track open write:track check:load write:load abort " && rig.book.waitingFor() == "the audio is paused" && rig.book.busy() && rig.host.history.empty());
    CHECK(rig.get().steps[0].apply.result == Result::None && !rig.get().steps[0].inPlace());
    rig.log.clear();
    CHECK(rig.book.pump() == kRetryMs && rig.log.empty());      // not before that
    run(rig.book, rig.host);
    CHECK(rig.get().state == State::Done && rig.book.waitingFor().empty() && all[0]->written == 3 && all[2]->written == 1 && rig.host.history.size() == 1);
    CHECK(rig.log.starts_with("check:track open write:track check:load write:load abort check:track open write:track check:load write:load check:notes write:notes [A task]"));
    CHECK(rig.step(0) == kOk && rig.step(1) == kOk && rig.step(2) == kOk && rig.putBack() == Refusal::None && rig.get().state == State::PutBack);

    // Stopped in between, or the project is closed.
    for (const bool stopped : { true, false }) {
        Batched cut;
        std::vector two{ cut.in("track"), cut.in("load", { 0 }) };
        two[1]->notNow = -1;
        cut.propose(two);
        cut.book.apply(cut.id);
        if (stopped) cut.book.stop(cut.id);
        else cut.host.project = 2;
        run(cut.book, cut.host);
        CHECK(!cut.book.busy() && cut.host.history.empty() && !cut.get().canPutBack() && cut.log.ends_with("abort "));
        CHECK(cut.get().refusal == (stopped ? Refusal::Withdrawn : Refusal::OtherProject));
    }

    Batched left;       // Cubase does not take it back: then it is not tried again
    std::vector two{ left.in("track"), left.in("load", { 0 }) };
    two[1]->notNow = -1;
    left.batch->aborts = false;
    left.propose(two);
    left.apply();
    CHECK(left.get().refusal == Refusal::LeftBehind && two[0]->written == 1 && !left.book.busy());

    Batched once;       // one before it cannot be written a second time
    two = { once.in("cut"), once.in("load", { 0 }) };
    two[0]->again = false;
    two[1]->notNow = 1;
    once.propose(two);
    once.apply();
    CHECK(once.get().state == State::Stopped && once.get().detail == "the audio is paused" && two[0]->written == 1 && once.host.history.empty() && !once.get().canPutBack());
}

// Cubase cannot take any of it yet: nothing is written before it can.
void openedLater()
{
    Batched rig;
    std::vector all{ rig.in("track"), rig.in("part", { 0 }) };
    rig.batch->notNow = 2;
    rig.propose(all);
    rig.log.clear();
    CHECK(rig.book.apply(rig.id) == Refusal::None && rig.log == "check:track check:part check:track open " && rig.book.waitingFor() == "the mixer is busy" && rig.book.busy());
    CHECK(rig.book.pump() == kRetryMs);
    run(rig.book, rig.host);
    CHECK(rig.get().state == State::Done && all[0]->written == 1 && rig.host.history.size() == 1 && rig.book.waitingFor().empty());

    rig.host.his("Move");       // not with the Undo then
    rig.batch->notNow = 1;
    CHECK(rig.putBack() == Refusal::None && rig.get().state == State::PutBack && all[0]->putBack == 1 && !rig.get().canPutBack());
}

void builtOnSomethingBetween()
{
    Batched rig;
    std::vector all{ rig.in("track"), script("load", { 0 }), rig.in("notes", { 0, 1 }) };
    rig.propose(all);
    rig.apply();
    CHECK(rig.log.find("write:track [A task] read:track check:load write:load read:load check:notes open write:notes [A task]") != std::string::npos);
    rig.host.his("Move");
    rig.putBack();
    CHECK(rig.log.find("back:notes") < rig.log.find("back:load") && rig.log.find("back:load") < rig.log.find("back:track"));
}

void allOrNothing()
{
    Batched rig;        // the last of three does not go
    std::vector all{ rig.in("track"), rig.in("part"), rig.in("notes") };
    all[2]->writes = { Progress::Status::Nothing, "a note lies outside the part" };
    rig.propose(all);
    rig.apply();
    CHECK(rig.log.ends_with("write:notes abort "));
    CHECK(rig.get().state == State::Stopped && rig.get().failedStep == 2u && rig.get().detail == "a note lies outside the part" && !rig.get().canPutBack());
    CHECK(rig.step(0) == "0 ok " && rig.step(1) == "0 ok " && rig.step(2) == "0 the step cannot be done now a note lies outside the part");

    Batched check;      // the same from its check, once the ones before are written
    std::vector two{ check.in("track"), check.in("part", { 0 }) };
    two[0]->duringWrite = [&] { two[1]->go = { Check::Verdict::Refuse, Refusal::StepRefused, "locked" }; };
    check.propose(two);
    check.apply();
    CHECK(check.log.ends_with("write:track check:part abort ") && check.get().failedStep == 1u && !check.get().canPutBack());

    Batched close;
    std::vector three{ close.in("track"), close.in("part") };
    close.batch->closes = { Check::Verdict::Refuse, Refusal::StepRefused, "Cubase refused it" };
    close.propose(three);
    close.apply();
    CHECK(close.get().state == State::Stopped && close.get().failedStep == 0u && close.step(1) == "0 ok " && !close.get().canPutBack());

    Batched open;
    std::vector four{ open.in("track") };
    open.batch->opens = { Check::Verdict::Refuse, Refusal::StepRefused, "Cubase is recording" };
    open.propose(four);
    open.apply();
    CHECK(four[0]->written == 0 && open.get().state == State::Stopped && open.get().detail == "Cubase is recording");

    Batched read;       // one of them does not show: it is named, all of them can be put back
    std::vector five{ read.in("track"), read.in("part") };
    five[0]->unsure = 3;
    five[1]->reads = Result::NotConfirmed;
    read.propose(five);
    read.apply();
    CHECK(read.get().failedStep == 1u && read.step(0) == kOk && read.get().canPutBack());

    Batched never;
    std::vector six{ never.in("track"), never.in("part") };
    six[1]->unsure = -1;
    never.propose(six);
    never.apply();
    CHECK(never.get().failedStep == 1u && never.step(0) == kOk && never.get().steps[1].apply.result == Result::Unknown && !never.book.busy());
}

void whatStaysHoldsTheRest()
{
    Batched rig;        // he changed some of the notes: the others go, the part and the track stay
    std::vector all{ rig.in("track"), rig.in("part", { 0 }), rig.in("notes", { 1 }), rig.in("other track") };
    rig.propose(all);
    rig.apply();
    rig.host.his("Change notes");
    all[2]->goBack.detail = "2 notes stay";
    all[2]->readsBack = Result::Partly;
    rig.putBack();
    CHECK(rig.log == "checkBack:other track checkBack:notes open back:other track back:notes [Put back: A task] readBack:notes readBack:other track ");
    CHECK(rig.step(2, true) == "3 ok 2 notes stay" && rig.step(3, true) == kOk);
    CHECK(rig.step(1, true) == "0 something that stays is built on it \"notes\" stays" && rig.get().steps[0].back.refusal == Refusal::Needed);
    CHECK(rig.get().canPutBack());

    all[2]->goBack = all[0]->goBack;       // the put back lies on top now: never undone for it
    all[3]->there = true;
    rig.book.look(rig.id);
    rig.host.undoneTo = 0;
    rig.putBack();
    CHECK(rig.host.undoneTo == 0 && rig.log.find("undo") == std::string::npos);
    while (rig.host.history.back().title == "Put back: A task") rig.host.history.pop_back();       // he undoes that
    for (auto& s : all) s->there = true;
    rig.book.look(rig.id);
    all[3]->there = false;
    rig.book.look(rig.id);

    all[2]->goBack = { Check::Verdict::Nothing, Refusal::None, {} };        // he deleted them himself and asks again
    rig.putBack();
    CHECK(rig.log == "checkBack:notes checkBack:part checkBack:track open back:part back:track [Put back: A task] readBack:track readBack:part ");
    CHECK(!rig.get().canPutBack());

    Batched no;         // Cubase does not take the put back: nothing of it is done, and it can be asked for again
    std::vector two{ no.in("track"), no.in("part", { 0 }) };
    no.propose(two);
    no.apply();
    no.host.his("Move");
    two[0]->writesBack = { Progress::Status::Nothing, "the track is locked" };
    no.putBack();
    CHECK(no.log.ends_with("back:part back:track abort ") && no.get().steps[1].inPlace() && no.step(0, true) == no.step(1, true) && no.get().canPutBack());
}

void cutOff()
{
    Batched rig;        // the mod goes while the batch is being written: Cubase keeps nothing of it
    std::vector all{ rig.in("track"), rig.in("part") };
    all[1]->duringWrite = [&] { rig.book.shutdown(); };
    rig.propose(all);
    rig.apply();
    CHECK(rig.log.ends_with("write:part abort ") && !rig.get().canPutBack() && rig.get().steps[0].apply.result == Result::None);

    Batched stop;       // from inside one of its checks
    std::vector two{ stop.in("track"), stop.in("part") };
    two[0]->duringWrite = [&] { stop.book.stop(stop.id); };
    stop.propose(two);
    stop.apply();
    CHECK(stop.log.ends_with("check:part abort ") && stop.get().state == State::Refused && stop.get().refusal == Refusal::Withdrawn);

    Batched gone;       // another project before it was read
    std::vector three{ gone.in("track"), gone.in("part") };
    gone.propose(three);
    gone.book.apply(gone.id);
    ++gone.host.project;
    run(gone.book, gone.host);
    CHECK(gone.get().steps[0].apply.result == Result::NotConfirmed && gone.get().steps[1].apply.result == Result::NotConfirmed);
}

// Cubase could not take a failed edit back: what was written may be there, so it is said and can be put back.
void leftInTheProject()
{
    Batched rig;
    std::vector all{ rig.in("track"), rig.in("part"), rig.in("notes") };
    all[1]->writes = { Progress::Status::Nothing, "the track is locked" };
    rig.batch->aborts = false;
    rig.propose(all);
    rig.apply();
    CHECK(rig.get().state == State::Stopped && rig.get().refusal == Refusal::LeftBehind && rig.get().detail == "the track is locked" && rig.get().failedStep == 1u);
    CHECK(rig.get().steps[0].apply.result == Result::Unknown && rig.get().steps[1].apply.result == Result::None && rig.get().steps[2].apply.result == Result::None && rig.get().canPutBack());

    Batched close;      // the same when it is closed
    std::vector two{ close.in("track"), close.in("part") };
    close.batch->closes = { Check::Verdict::Refuse, Refusal::LeftBehind, "the project is full" };
    close.propose(two);
    close.apply();
    CHECK(close.get().refusal == Refusal::LeftBehind && close.get().steps[0].apply.result == Result::Unknown && close.get().steps[1].apply.result == Result::Unknown && close.get().canPutBack());

    Batched stop;       // and when he stops it
    std::vector three{ stop.in("track"), stop.in("part") };
    three[0]->duringWrite = [&] { stop.book.stop(stop.id); };
    stop.batch->aborts = false;
    stop.propose(three);
    stop.apply();
    CHECK(stop.get().state == State::Stopped && stop.get().refusal == Refusal::LeftBehind && stop.get().canPutBack());

    Batched back;       // and on the way back
    std::vector four{ back.in("track"), back.in("part") };
    back.propose(four);
    back.apply();
    four[0]->writesBack = { Progress::Status::Nothing, "it is locked" };
    back.host.his("Move");
    back.batch->aborts = false;
    back.putBack();
    CHECK(back.get().steps[0].back.refusal == Refusal::LeftBehind && back.get().steps[1].back.refusal == Refusal::LeftBehind && back.get().canPutBack());
}

void heUndoesItHimself()
{
    Batched rig;
    std::vector all{ rig.in("track"), script("volume") };
    rig.propose(all);
    all[0]->there = true;
    CHECK(!rig.book.look(rig.id));
    rig.apply();
    CHECK(!rig.book.look(rig.id) && rig.get().steps[0].inPlace());
    all[0]->there = false;
    const auto rows = std::exchange(rig.host.history, {});
    CHECK(rig.book.look(rig.id) && !rig.book.look(rig.id));
    CHECK(!rig.get().steps[0].inPlace() && rig.get().steps[1].inPlace() && rig.get().state == State::Done && rig.get().canPutBack());
    rig.putBack();
    CHECK(all[0]->putBack == 0 && all[1]->putBack == 1 && !rig.get().canPutBack());
    all[0]->there = true;       // Redo
    rig.host.history = rows;
    CHECK(rig.book.look(rig.id) && rig.get().canPutBack());
    rig.putBack();
    CHECK(rig.log == "undo " && !rig.get().canPutBack());
    all[0]->there = false;
    rig.book.look(rig.id);
    CHECK(!rig.get().canPutBack());

    ++rig.host.project;
    all[0]->there = true;
    CHECK(!rig.book.look(rig.id) && !rig.book.look("nonsense"));
}

}  // namespace

void batchTests()
{
    allTogether();
    onlyAsAWhole();
    onlyAsAWholeOnAnother();
    settledAfterTheUndo();
    notNow();
    againLater();
    openedLater();
    builtOnSomethingBetween();
    allOrNothing();
    whatStaysHoldsTheRest();
    cutOff();
    leftInTheProject();
    heUndoesItHimself();
}

}  // namespace cunductor::edit::test
