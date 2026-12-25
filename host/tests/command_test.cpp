// Cubase's own commands through the host piece, on a made-up Cubase.
#include "cunductor/command.h"

#include "cunductor/edit_history.h"
#include "cunductor/fake_cubase.h"
#include "cunductor/host.h"

#include "check.h"

using namespace cunductor::host;

namespace {

using C = FakeCubase;
using Took = CommandRun::Took;

const Command kDuplicate{ "Edit", "Duplicate" };

void theList()
{
    C cubase;
    CHECK(commandsMissing().empty());
    cubase.addCommand({ "Edit", "Duplicate", "编辑", "复制", "Ctrl+D" });
    cubase.addCommand({ "Macro", "Twice", "宏", "Twice", "", [] { return 1; }, { "Edit/Duplicate", "Edit/Duplicate" }, false });
    const std::vector<Command> all = commands();
    CHECK(all.size() == 3 && all[1].name == "Duplicate" && all[1].nameShown == "复制" && all[1].keys == "Ctrl+D" && !all[1].macro && all[2].macro);
    CHECK(commandsOf(all[2]).size() == 2 && commandsOf(all[1]).empty());
    CHECK(canRun(all[1]) == true && canRun(all[2]) == false && !canRun({ "Edit", "Triplicate" }));

    stop();
    cubase.noCommands = true;
    CHECK(start(table()).empty() && !commandsMissing().empty() && commands().empty() && !canRun(kDuplicate));
    Outcome refused;
    CHECK(!CommandRun::start(kDuplicate, 0, refused) && !refused.later && !refused.why.empty());
}

void aRun()
{
    C cubase;
    cubase.addCommand({ "Edit", "Duplicate", "", "", "", [&] {
        cubase.edit("Duplicate", [](C&) {});
        cubase.edit("Name", [](C&) {});
        return 1;
    } });
    cubase.edit("His", [](C&) {});
    Outcome refused;
    cubase.busy = true;
    CHECK(!CommandRun::start(kDuplicate, 0, refused) && refused.later);
    cubase.busy = false;
    CHECK(!CommandRun::start({ "Edit", "Triplicate" }, 0, refused) && !refused.later && !refused.why.empty());

    auto run = CommandRun::start(kDuplicate, 0, refused);
    CHECK(run && run->ask() == Took::No && cubase.ran.empty());
    cubase.turn();
    CHECK(run->ask() == Took::No && run->rows().empty() && cubase.ran.size() == 1);
    CHECK(!CommandRun::start(kDuplicate, 0, refused) && refused.later);        // one at a time
    cubase.window = "Statistics";
    CHECK(run->window() == "Statistics");
    cubase.turn();
    CHECK(run->ask() == Took::Yes && run->rows().size() == 2);

    // both rows by one number, and gone together
    const uint64_t one = asOne(run->rows());
    std::vector<HistoryRow> rows = historyRows();
    CHECK(one == run->rows()[1] && rows.size() == 3 && rows[0].id == one && rows[0].title == "Name" && rows[1].id == one && !rows[2].id && newestRow() == one);
    CHECK(undoTo(one).ok && cubase.rows.size() == 1 && cubase.rows[0].title == "His");
    CHECK(!asOne({}) && asOne({ 7 }) == 7);

    // one that computes first
    for (const int wait : { 0, 1000 }) {
        cubase.commands.back().late = 3;
        run = CommandRun::start(kDuplicate, wait, refused);
        for (int i = 0; i < 3; ++i) cubase.turn();
        CHECK(run->ask() == (wait ? Took::No : Took::Yes));
        for (int i = 0; i < 3; ++i) cubase.turn();
        CHECK(run->ask() == Took::Yes && run->rows().size() == (wait ? 2u : 0u));
    }
    cubase.commands.back().late = 0;
    cubase.rows.clear();

    // it had to wait after all
    const size_t ran = cubase.ran.size();
    run = CommandRun::start(kDuplicate, 0, refused);
    cubase.busy = true;
    cubase.turn();
    CHECK(run->ask() == Took::Busy && run->rows().empty() && cubase.ran.size() == ran);
    for (const auto& [answer, took] : { std::pair{ 0, Took::Nobody }, std::pair{ -1, Took::Refused } }) {
        cubase.busy = false;
        cubase.commands.back().does = [answer = answer] { return answer; };
        run = CommandRun::start(kDuplicate, 0, refused);
        cubase.turn();
        cubase.turn();
        CHECK(run->ask() == took);
    }
}

} // namespace

void commandTests()
{
    theList();
    aRun();
}
