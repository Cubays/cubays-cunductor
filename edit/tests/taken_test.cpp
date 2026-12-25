// What of a task is gone: by his hand, by a later task of ours, or because it never showed.
#include "check.h"
#include "script_step.h"

namespace cunductor::edit::test {
namespace {

struct Told : Rig {
    std::shared_ptr<FakeBatch> batch = std::make_shared<FakeBatch>(&log, host);
    std::shared_ptr<Script> in(const std::string& name)
    {
        auto s = script(name);
        s->batch = batch;
        s->there = true;
        return s;
    }
    std::shared_ptr<Script> on(const std::string& name)
    {
        auto s = script(name);
        s->there = true;
        return s;
    }
    std::string add(const std::vector<std::shared_ptr<Script>>& all)
    {
        propose(all);
        apply();
        return id;
    }
    const StepRecord& at(const std::string& task, size_t i = 0) { return book.look(task), book.peek(task)->steps[i]; }
    void back(const std::vector<std::string>& ids)
    {
        log.clear();
        CHECK(book.putBack(ids) == Refusal::None);
        run(book, host);
    }
};

void byALaterTask()
{
    Told rig;
    const auto bypass = rig.on("bypass"), remove = rig.on("remove");
    const std::string first = rig.add({ rig.on("other"), bypass });
    remove->duringWrite = [&] { bypass->there = false; };
    remove->inside = [&](const std::string& call) { if (call == "back") bypass->there = true, remove->there = false; };
    const std::string second = rig.add({ remove });
    CHECK(rig.at(first, 1).replaced && !rig.at(first, 1).inPlace() && !rig.at(first, 0).replaced);

    // Both go back: when the older one has its turn, what was taken from it is there again.
    rig.back({ second, first });
    CHECK(rig.log.find("back:remove") < rig.log.find("back:bypass") && bypass->putBack == 1 && rig.at(first, 1).back.result == Result::Applied);

    Told his;           // he has undone both, the later one first
    const auto mute = his.on("mute"), open = his.on("open");
    const std::string a = his.add({ mute });
    open->duringWrite = [&] { mute->there = false; };
    his.add({ open });
    CHECK(his.at(a).replaced);
    open->there = false;
    CHECK(!his.at(a).replaced);         // and what he did to it before that is his
    mute->there = true;
    CHECK(his.at(a).inPlace());

    Told before;        // he had taken it away before the other task came
    const auto part = before.on("part");
    const std::string b = before.add({ part });
    part->there = false;
    before.add({ before.on("track") });
    CHECK(!before.at(b).replaced && !before.at(b).inPlace());

    Told one;           // a later step of the same task
    const auto volume = one.on("volume"), gone = one.on("delete");
    gone->duringWrite = [&] { volume->there = false; };
    const std::string c = one.add({ volume, gone });
    CHECK(one.at(c).replaced && !one.at(c, 1).replaced);
}

// What it was done to is gone, and nothing was taken back.
void lost()
{
    Told rig;           // by his hand: it stands, a task that comes later has nothing to do with it, and put back says why not
    const auto bypass = rig.on("bypass");
    const std::string first = rig.add({ bypass });
    bypass->there = false;
    bypass->lost = true;
    bypass->goBack = { Check::Verdict::Refuse, Refusal::PluginReplaced, {} };
    rig.add({ rig.on("other") });
    CHECK(rig.at(first).inPlace() && !rig.at(first).replaced);
    rig.back({ first });
    CHECK(rig.at(first).back.refusal == Refusal::PluginReplaced && rig.at(first).inPlace() && !bypass->putBack);

    Told ours;          // by a later task: replaced, until that one goes back
    const auto sound = ours.on("sound"), remove = ours.on("remove");
    const std::string a = ours.add({ sound });
    remove->duringWrite = [&] { sound->there = false, sound->lost = true; };
    const std::string b = ours.add({ remove });
    CHECK(ours.at(a).replaced && !ours.at(a).inPlace());
    remove->inside = [&](const std::string& call) { if (call == "back") sound->there = true, sound->lost = false, remove->there = false; };
    sound->inside = [&](const std::string& call) { if (call == "back") sound->there = false; };
    ours.back({ b, a });
    CHECK(sound->putBack == 1 && !ours.at(a).inPlace());

    Told his;           // ... but he has put another one there: that one has nothing left to do, and the older one says why not
    const auto level = his.on("level"), cut = his.on("cut");
    const std::string c = his.add({ level });
    cut->duringWrite = [&] { level->there = false, level->lost = true; };
    const std::string d = his.add({ cut });
    cut->goBack = { Check::Verdict::Nothing, Refusal::None, {} };
    level->goBack = { Check::Verdict::Refuse, Refusal::PluginReplaced, {} };
    his.back({ d, c });
    CHECK(his.at(c).back.refusal == Refusal::PluginReplaced && his.at(c).inPlace() && !level->putBack);

    for (const bool both : { false, true }) {       // with a row: no Undo for its own sake, and gone through it is still not back
        Told rows;
        const std::string below = rows.add({ rows.in("track") });
        const auto curve = rows.in("curve");
        const std::string on = rows.add({ curve });
        curve->there = false;
        curve->lost = true;
        curve->goBack = { Check::Verdict::Refuse, Refusal::PluginReplaced, {} };
        rows.back(both ? std::vector{ on, below } : std::vector{ on });
        CHECK(rows.at(on).back.refusal == Refusal::PluginReplaced && rows.at(on).inPlace() && rows.at(below).inPlace() == !both);
        CHECK((rows.log.find("undo") == std::string::npos) == !both && rows.host.history.size() == (both ? 0u : 2u));
    }
}

// A removal went back, and then what had put the thing there: it is absent again, and he has done nothing.
void placeGone()
{
    for (const bool together : { false, true }) {
        Told rig;
        const auto add = rig.on("add"), remove = rig.on("remove");
        const std::string first = rig.add({ add });
        remove->inside = [&](const std::string& call) { if (call == "back") remove->there = false, add->there = true; };
        add->inside = [&](const std::string& call) { if (call == "back") add->there = false, remove->there = true; };
        remove->duringWrite = [&] { add->there = false; };
        const std::string second = rig.add({ remove });
        if (together) rig.back({ second, first });
        else rig.back({ second }), rig.at(first), rig.back({ first });
        CHECK(!rig.at(first).inPlace() && !rig.at(second).inPlace());
        remove->there = false;          // the thing is there again, and he takes it out himself
        CHECK(!rig.at(second).inPlace());
        remove->there = true;
        CHECK(rig.at(second).inPlace());
    }

    Told one;                           // both in one task
    const auto add = one.on("add"), remove = one.on("remove");
    remove->inside = [&](const std::string& call) { if (call == "back") remove->there = false; };
    add->inside = [&](const std::string& call) { if (call == "back") add->there = false, remove->there = true; };
    const std::string id = one.add({ add, remove });
    one.back({ id });
    CHECK(!one.at(id).inPlace() && !one.at(id, 1).inPlace());
}

// Its row is in the Edit History, though the read back did not show it: that locks nothing below.
void aRowOfOurs()
{
    Told rig;
    const std::string first = rig.add({ rig.in("track") });
    const auto move = rig.in("move");
    move->reads = Result::NotConfirmed;
    move->there = false;
    const std::string second = rig.add({ move });
    CHECK(rig.book.peek(second)->state == State::Stopped && !rig.at(second).inPlace() && rig.host.history.size() == 2);
    const Above above = rig.book.above(first);
    CHECK(above.inTheWay.empty() && above.tasks == std::vector{ second });
    rig.back({ second, first });
    CHECK(rig.log == "undo " && rig.host.history.empty() && rig.book.peek(first)->state == State::PutBack);

    Told his;
    const std::string a = his.add({ his.in("track") });
    his.host.his("Move");
    CHECK(his.book.above(a).inTheWay == "Move");
}

// A colour or a name that does not come out: the others are done all the same.
void whatOnlyLooks()
{
    for (const int how : { 0, 1, 2 }) {
        Told rig;
        const auto track = rig.in("track"), colour = rig.in("colour"), notes = rig.in("notes"), load = rig.on("load");
        colour->what.looks = true;
        if (how == 0) colour->reads = Result::NotConfirmed;
        if (how == 1) colour->writes = { Progress::Status::Nothing, "it does not take it" };
        if (how == 2) track->duringWrite = [&] { colour->go = { Check::Verdict::Refuse, Refusal::StepRefused, "it does not take it" }; };     // after the task was checked
        const std::string id = rig.add({ track, load, colour, notes });
        const Receipt& r = *rig.book.peek(id);
        CHECK(r.state == State::Done && !r.failedStep && load->written == 1 && notes->written == 1);
        CHECK(r.steps[2].apply.result == (how ? Result::None : Result::NotConfirmed) && (how == 0 || r.steps[2].apply.detail == "it does not take it"));
    }
    Told alone;
    const auto colour = alone.in("colour");
    colour->what.looks = true;
    colour->writes = { Progress::Status::Nothing, {} };
    alone.add({ colour, alone.on("load") });
    CHECK(alone.get().state == State::Done && alone.host.history.empty() && alone.get().steps[1].apply.result == Result::Applied);

    Told notes;         // anything else still ends the task
    const auto part = notes.in("part");
    part->reads = Result::NotConfirmed;
    notes.add({ part, notes.on("load") });
    CHECK(notes.get().state == State::Stopped && notes.get().steps[1].apply.result == Result::None);
}

// Known only once it is done: that it has changed nothing, and which row of Cubase's it made.
void knownAfterwards()
{
    Told rig;
    const auto view = rig.on("view"), name = rig.on("name");
    view->there = std::nullopt;
    view->keepsSo = true;
    const std::string id = rig.add({ view, name });
    CHECK(rig.at(id).keeps && !rig.at(id).inPlace() && !rig.at(id, 1).keeps);
    rig.back({ id });
    CHECK(!view->putBack && name->putBack == 1 && rig.book.peek(id)->state == State::PutBack);

    Told late;
    const auto command = late.on("command");
    uint64_t row = 0;
    command->row = [&] { return row; };
    command->inside = [&](const std::string& call) { if (call == "read") row = late.host.row("Quantize"); };
    const std::string c = late.add({ command });
    late.back({ c });
    CHECK(late.log.find("undo") != std::string::npos && late.host.history.empty() && !command->putBack);
}

}  // namespace

void takenTests()
{
    byALaterTask();
    lost();
    placeGone();
    aRowOfOurs();
    whatOnlyLooks();
    knownAfterwards();
}

}  // namespace cunductor::edit::test
