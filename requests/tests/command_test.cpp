// Cubase's own commands for a client: found by words, run as steps, taken back, and those that are not run.
#include "commands.h"
#include "cunductor/requests.h"
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;

Json find(std::string args)
{
    std::replace(args.begin(), args.end(), '\'', '"');
    Request r;
    r.op = "find";
    r.args = Json::parse(args).value_or(Json());
    const auto reply = answer(r)();
    return reply && reply->ok ? reply->result : Json();
}

// Some commands of the real list, each doing something of its own kind.
struct CommandWorld : SongWorld {
    uint64_t bass = cubase.addTrack(C::kAudio, "Bass");

    CommandWorld()
    {
        const auto add = [&](const char* category, const char* name, const char* categoryShown, const char* shown, const char* keys, std::function<int()> does) {
            cubase.addCommand({ category, name, categoryShown, shown, keys, std::move(does) });
        };
        add("MIDI", "Quantize", "MIDI", "量化 MIDI 事件", "Q", [this] { return cubase.edit("Quantize", [](C& c) { c.track("Bass")->name = "Bass 2"; }), 1; });
        add("MIDI", "Quantize Setup", "MIDI", "量化设置", "", [] { return 1; });
        add("Edit", "Split Loop", "编辑", "在定位器处分割", "", [this] {
            cubase.edit("Split", [](C& c) { c.track("Bass")->name = "A"; });
            cubase.edit("Split again", [](C& c) { c.track("A")->name = "B"; });
            return 1;
        });
        add("Edit", "Select All", "编辑", "全选", "Ctrl+A", [this] { return cubase.track(bass)->selected = true, 1; });
        add("Edit", "Undo", "编辑", "撤销", "Ctrl+Z", [] { return 1; });
        add("Edit", "Take Back", "编辑", "收回", "", [this] { return cubase.undo(), 1; });      // for what Undo and Redo leave, which are not run
        add("Edit", "Do Again", "编辑", "再做", "", [this] { return cubase.redo(), 1; });
        add("Edit", "Louder", "编辑", "更响", "", [this] { return cubase.fader(bass, -3), 1; });
        add("Edit", "Softer Twice", "编辑", "更轻两次", "", [this] { return cubase.fader(bass, -6), cubase.mixApart = true, cubase.fader(bass, -9), 1; });
        add("Edit", "Both", "编辑", "两者", "", [this] { return cubase.edit("Both", [](C& c) { c.track("Bass")->name = "C"; }), cubase.fader(bass, -3), 1; });
        add("Transport", "Start", "走带", "开始", "Enter", [] { return 1; });
        add("Transport", "Record", "走带", "录音", "*", [] { return 1; });
        add("File", "Quit", "文件", "退出", "Ctrl+Q", [] { return 1; });
        add("Cubays", "cunductor.show", "Cubays", "Cunductor", "", [] { return 1; });
        add("Edit", "Bounce It", "编辑", "并入", "", [this] { return cubase.dialog = "Bounce", 1; });
        add("Process", "Reverse", "处理", "反转", "", [this] { return cubase.window = "Direct Offline Processing", 1; });
        cubase.addCommand({ "Macro", "Twice", "宏", "Twice", "", [this] { return cubase.edit("Twice", [](C& c) { c.track("Bass")->name = "M"; }), 1; }, { "Edit/Split Loop", "MIDI/Quantize" } });
        cubase.addCommand({ "Macro", "Print It", "宏", "Print It", "", [] { return 1; }, { "Edit/Select All", "File/Quit" } });
        cubase.addCommand({ "Macro", "In It", "宏", "In It", "", [] { return 1; }, { "Macro/Print It" } });
        cubase.addCommand({ "Macro", "Open Sesame", "宏", "Open Sesame", "", [] { return 1; }, { "Edit/Select All" } });
        cubase.addCommand({ "Macro", "Nothing", "宏", "Nothing", "", [] { return 1; }, { "Gone/Gone" } });
    }
    static std::string runs(const std::string& command) { return "{'kind':'command.run','command':'" + command + "'}"; }
    void command(const std::string& id) { run("[" + runs(id) + "]"); }
    std::string refusal(const std::string& id) { return refused("[" + runs(id) + "]"); }
    double volume() { return cubase.channel(bass).volume; }
};

void searching()
{
    CommandWorld s;
    const Json quantize = find("{'what':'commands','words':'quantize'}"), chinese = find("{'what':'commands','words':'量化'}");
    CHECK(quantize["total"].intOr(0) == 2 && quantize["next"].isNull());
    CHECK(quantize["commands"].items()[0].dump() == "{\"id\":\"MIDI/Quantize\",\"shown\":\"MIDI: 量化 MIDI 事件\",\"keys\":\"Q\"}");
    CHECK(quantize["commands"].items()[1]["refused"].str().find("window") != std::string::npos);
    CHECK(chinese["total"].intOr(0) == 2);
    CHECK(find("{'what':'commands','words':'midi quantize setup'}")["total"].intOr(0) == 1);         // category and name
    CHECK(find("{'what':'commands','words':'EDIT softer'}")["total"].intOr(0) == 1 && find("{'what':'commands','words':'softer record'}")["total"].intOr(9) == 0);
    const Json page = find("{'what':'commands','max':3}");
    CHECK(page["commands"].items().size() == 3 && page["next"].intOr(0) == 4 && page["total"].intOr(0) == (int64_t)s.cubase.commands.size());

    s.cubase.commands[1].can = false;
    CHECK(find("{'what':'commands','words':'midi/quantize'}")["total"].intOr(9) == 0);
    CHECK(!find("{'what':'commands','words':'quantize'}")["commands"].items()[0]["now"].boolOr(true));
    const Json macro = find("{'what':'commands','words':'twice'}")["commands"].items()[0];
    CHECK(macro["id"].str() == "Macro/Twice" && macro["macro"].dump() == "[\"Edit/Split Loop\",\"MIDI/Quantize\"]" && !macro.has("refused") && !macro.has("now"));

    host::stop();
    s.cubase.noCommands = true;
    CHECK(host::start(host::table()).empty());
    CHECK(!find("{'what':'commands'}")["unavailable"].str().empty() && s.refusal("Edit/Undo").starts_with("unavailable: "));
}

void notRun()
{
    CommandWorld s;
    CHECK(s.refusal("File/Quit").starts_with("command_refused: ") && s.refusal("File/Quit").find("closes") != std::string::npos);
    CHECK(s.refusal("Transport/Record").find("starts a recording") != std::string::npos);
    CHECK(s.refusal("Cubays/cunductor.show").find("belongs to Cubays") != std::string::npos);
    CHECK(s.refusal("MIDI/Quantize Setup").find("window") != std::string::npos);
    CHECK(s.refusal("Edit/Undo").find("cunductor_put_back") != std::string::npos && s.refusal("MixConsole History/Undo MixConsole Step").find("whoever made it") != std::string::npos);
    CHECK(s.refusal("Macro/Print It").find("File/Quit") != std::string::npos);
    CHECK(s.refusal("Macro/In It").find("File/Quit") != std::string::npos);        // a macro in a macro
    CHECK(s.refusal("Macro/Nothing").starts_with("command_refused: "));
    CHECK(s.refusal("Macro/Open Sesame") == "taken");                               // his own name says nothing
    CHECK(s.refusal("Edit/Quantise").starts_with("no_such_command: ") && s.refusal("").starts_with("bad_step: "));
    s.propose("[" + s.runs("Edit/Split") + "]");
    CHECK(s.refusal("Edit/Split").starts_with("no_such_command: ") && ::cunductor::requests::commandsWith("Split").size() == 1);
    s.propose("[" + s.runs("Edit/split") + "]");
    s.cubase.commands[1].can = false;
    CHECK(s.refusal("MIDI/Quantize").starts_with("command_not_now: ") && s.refusal("MIDI/Quantize").find("in front in Cubase is \"Project\"") != std::string::npos);
    CHECK(s.cubase.ran.empty());

    // names alone say it of what no list has
    const auto refusedByName = [&](const std::string& name, const std::string& shown) {
        s.cubase.addCommand({ "New", name, "New", shown, "", [] { return 1; } });
        return s.refusal("New/" + name).starts_with("command_refused: ");
    };
    CHECK(refusedByName("Open Thing", "x") && refusedByName("View: Open/Close It", "x") && refusedByName("Rename It", "x") && refusedByName("Thing Settings", "x") && refusedByName("ThingSetup", "x"));
    s.cubase.addCommand({ "Process Plug-in", "0123", "", "Delay", "", [] { return 1; } });
    CHECK(s.refusal("Process Plug-in/0123").starts_with("command_refused: "));
    CHECK(refusedByName("Thing", "Thing...") && refusedByName("Other Thing", "其他\xE2\x80\xA6") && !refusedByName("Open Thing in Lower Zone", "x") && !refusedByName("Reopen", "x"));

    // read only: nothing is run
    s.w.ahead = false;
    s.w.desk->modeChanged();
    CHECK(s.refusal("Edit/Select All").starts_with("read_only: ") && s.cubase.ran.empty());
}

void inTheEditHistory()
{
    CommandWorld s;
    s.cubase.track(s.bass)->selected = true;
    s.command("MIDI/Quantize");
    Json j = s.step(0);
    CHECK(s.stepState(0) == "done" && s.cubase.ran == std::vector<std::string>{ "MIDI/Quantize" } && j["what"].str() == "MIDI/Quantize");
    CHECK(j["changed"].items().size() == 1 && j["changed"].items()[0]["title"].str() == "Quantize" && j["changed"].items()[0]["what"].str() == "track renamed" && !j.has("entry") && !j.has("undid"));
    CHECK(s.cubase.framedTracks == std::vector{ s.bass });
    CHECK(j["selected"].isObject() && s.result()["can_put_back"].boolOr(false) && s.w.windowState() == TaskState::Done);
    CHECK(s.w.last.steps.size() == 1 && s.w.last.steps[0].reached && s.w.last.steps[0].reached->text == "Quantize");
    s.putBack();
    CHECK(s.cubase.track("Bass") && s.cubase.rows.empty() && s.w.windowState() == TaskState::PutBack && s.stepState(0) == "put_back");
    s.cubase.redo();
    s.later();
    CHECK(s.stepState(0) != "put_back");                                             // he has done it again

    CommandWorld two;                                                                // two rows, and a macro after it: one click each
    two.his();
    two.command("Edit/Split Loop");
    CHECK(two.step(0)["changed"].items().size() == 2 && two.cubase.track("B"));
    two.putBack();
    CHECK(two.cubase.track("Bass") && two.cubase.rows.size() == 1 && two.w.windowState() == TaskState::PutBack);
    two.command("Macro/Twice");
    CHECK(two.stepState(0) == "done" && two.cubase.track("M"));
    two.cubase.undo();                                                               // he undoes it himself
    two.later();
    CHECK(two.stepState(0) == "put_back");

    CommandWorld top;                                                                // something of his came on top
    top.command("MIDI/Quantize");
    top.his();
    top.putBack();
    CHECK(top.cubase.track("Bass 2") && top.stepState(0) == "kept" && top.step(0)["why"].str().find("\"His\" came after it") != std::string::npos);
}

void inTheMixConsoleHistory()
{
    CommandWorld s;
    s.cubase.fader(s.bass, -12);                                                     // his, ten seconds are not over
    s.command("Edit/Louder");
    CHECK(s.volume() == -3 && s.cubase.mixRows.size() == 2 && s.cubase.framedTracks == std::vector{ s.bass });
    const Json change = s.step(0)["changed"].items().at(0);
    CHECK(change["what"].str() == "Volume" && change["old"].str() == "-12.00 dB" && change["new"].str() == "-3.00 dB" && s.result()["can_put_back"].boolOr(false));
    s.putBack();
    CHECK(std::abs(s.volume() + 12) < 0.1 && s.cubase.mixRows.size() == 1 && s.stepState(0) == "put_back");

    s.command("Edit/Softer Twice");
    CHECK(s.cubase.mixRows.size() == 3 && s.stepState(0) == "done");
    s.putBack();
    CHECK(s.cubase.mixRows.size() == 1 && s.w.windowState() == TaskState::PutBack);

    s.command("Edit/Louder");
    s.cubase.mixApart = true;
    s.cubase.fader(s.bass, -20);
    s.putBack();
    CHECK(s.volume() == -20 && s.stepState(0) == "kept");                            // his is on top

    CommandWorld both;                                                               // a row in each
    both.command("Edit/Both");
    CHECK(both.cubase.track("C") && both.step(0)["changed"].items().size() == 2);
    both.putBack();
    CHECK(both.cubase.track("Bass") && both.cubase.mixRows.empty() && both.cubase.rows.empty() && both.w.windowState() == TaskState::PutBack);
    both.command("Edit/Both");
    both.his();
    both.putBack();
    CHECK(both.cubase.track("C") && both.cubase.mixRows.size() == 1 && both.stepState(0) == "kept");       // nothing of it, not half
}

void withoutAnEntry()
{
    CommandWorld s;
    s.command("Transport/Start");
    const Json j = s.step(0);
    CHECK(s.cubase.framedTracks.empty());
    CHECK(s.stepState(0) == "done" && j["entry"].str().starts_with("none") && !j.has("changed") && !s.result()["can_put_back"].boolOr(false));
    CHECK(s.w.last.steps[0].reached && s.w.last.steps[0].reached->text == "no entry in the Edit History" && !s.w.offers("Put back"));

    s.his();
    s.command("Edit/Take Back");
    CHECK(s.cubase.rows.empty() && s.step(0)["undid"].dump() == "[\"His\"]" && !s.result()["can_put_back"].boolOr(false));
    s.command("Edit/Do Again");
    CHECK(s.cubase.rows.size() == 1 && s.step(0)["redid"].dump() == "[\"His\"]" && s.step(0)["entry"].str().starts_with("none"));

    s.command("Process/Reverse");                                                    // a window that waits for nobody
    CHECK(s.stepState(0) == "done" && s.step(0)["opened"].str() == "Direct Offline Processing");
}

void whatCubaseSays()
{
    CommandWorld s;
    s.cubase.addCommand({ "Edit", "Nobody", "", "", "", [] { return 0; } });
    s.cubase.addCommand({ "Edit", "Refuses", "", "", "", [] { return -1; } });
    for (const char* id : { "Edit/Nobody", "Edit/Refuses" }) {
        s.command(id);
        CHECK(s.stepState(0) == "refused" && s.step(0)["why"].str().find("does not take the command") != std::string::npos && !s.result()["can_put_back"].boolOr(false));
    }

    // a dialog that no list knew of: nothing is closed, the client is told, and it goes on when he is through
    s.command("Edit/Bounce It");
    s.w.going = World::held();
    for (int i = 0; i < 20; ++i) s.w.step();
    CHECK(s.result()["state"].str() == "running" && s.step(0)["opened"].str() == "Bounce" && !s.result()["waiting_for"].isNull() && s.cubase.dialog == "Bounce");
    s.cubase.edit("Bounce", [](C& c) { c.track("Bass")->name = "Bounced"; });
    s.cubase.dialog.clear();
    s.w.going = {};
    s.w.run();
    CHECK(s.stepState(0) == "done" && s.step(0)["changed"].items().size() == 1 && s.step(0)["opened"].str() == "Bounce");      // it is told though he has closed it
    s.putBack();
    CHECK(s.cubase.track("Bass"));

    // not at this moment: tried again
    s.propose("[" + s.runs("MIDI/Quantize") + "]");
    s.cubase.busy = true;
    s.w.press("Apply");
    for (int i = 0; i < 5; ++i) s.w.step();
    CHECK(s.result()["state"].str() == "running" && !s.cubase.track("Bass 2"));
    s.cubase.busy = false;
    s.w.run();
    CHECK(s.stepState(0) == "done" && s.cubase.track("Bass 2"));
}

// A command that works in one place says so when nothing came of it, and only then.
void theFocus()
{
    CommandWorld s;
    const auto add = [&](const char* category, const char* name, std::function<int()> does) { s.cubase.addCommand({ category, name, "", "", "", std::move(does) }); };
    add("Mixer", "Bypass: EQs", [] { return 0; });
    add("Mixer", "Show Notepad", [] { return 1; });
    add("Mixer", "Louder", [&] { return s.cubase.fader(s.bass, -3), 1; });
    add("Score Editor", "Flip", [] { return 1; });
    s.cubase.commands.back().can = false;
    s.cubase.addCommand({ "Macro", "Mixer Too", "", "", "", [] { return 1; }, { "Edit/Select All", "Mixer/Show Notepad" } });
    for (const char* id : { "Mixer/Bypass: EQs", "Mixer/Show Notepad", "Macro/Mixer Too" }) {
        s.command(id);
        CHECK(s.step(0)["focus"].str().find("works in the MixConsole") != std::string::npos);
    }
    s.command("Mixer/Louder");
    CHECK(s.stepState(0) == "done" && !s.step(0).has("focus"));
    s.command("Transport/Start");
    CHECK(s.stepState(0) == "done" && !s.step(0).has("focus"));
    CHECK(s.refusal("Score Editor/Flip").find("the focus in the Score Editor") != std::string::npos);
}

// Offline processes compute first: the row comes long after Cubase has given the command back.
void lateRows()
{
    CommandWorld s;
    const uint64_t event = s.cubase.addAudio(s.bass, 0, 4, "a.wav");
    const auto it = [&](const char* category, const char* name) {
        s.cubase.addCommand({ category, name, "", "", "", [&] { return s.cubase.edit("Add Pitch Shift", [](C& c) { c.track("Bass")->name = "Deep"; }), 1; } });
        s.cubase.commands.back().late = 12;
    };
    it("Process", "Pitch Shift");
    s.command("Process/Pitch Shift");                                                // nothing is selected: it waits for nothing
    CHECK(s.stepState(0) == "done" && s.step(0)["entry"].str().starts_with("none") && !s.result()["can_put_back"].boolOr(false));
    for (int i = 0; i < 15; ++i) s.cubase.turn();
    s.cubase.undo();

    s.cubase.audio(event)->selected = true;
    s.cubase.addCommand({ "Macro", "Deep", "", "", "", [] { return 1; }, { "Edit/Select All", "Process/Pitch Shift" } });
    s.cubase.commands.back().late = 12;
    s.cubase.commands.back().does = s.cubase.commands[s.cubase.commands.size() - 2].does;
    for (const char* id : { "Process/Pitch Shift", "Macro/Deep" }) {
        s.command(id);
        CHECK(s.stepState(0) == "done" && s.step(0)["changed"].items().size() == 1 && s.cubase.track("Deep") && s.result()["can_put_back"].boolOr(false));
        s.putBack();
        CHECK(s.cubase.track("Bass") && s.w.windowState() == TaskState::PutBack);
    }
}

void several()
{
    CommandWorld s;
    CHECK(s.refused("[{'kind':'track.rename','track':'" + s.track("Bass") + "','name':'X'}," + s.runs("Edit/Take Back") + "]").starts_with("bad_step: A command of Cubase"));
    CHECK(s.refused("[" + s.runs("Edit/Take Back") + ",{'kind':'track.rename','track':'" + s.track("Bass") + "','name':'X'}]").starts_with("bad_step: A command of Cubase"));

    s.cubase.commands[1].can = false;                                                // only once something is selected
    s.cubase.commands[4].does = [&] { return s.cubase.commands[1].can = true, 1; };
    s.run("[" + s.runs("Edit/Select All") + "," + s.runs("MIDI/Quantize") + "," + s.runs("Edit/Louder") + "]");
    CHECK(s.result()["state"].str() == "done" && s.cubase.ran.size() == 3 && s.cubase.track("Bass 2") && s.volume() == -3);
    s.putBack();
    CHECK(s.cubase.track("Bass") && s.cubase.rows.empty() && s.cubase.mixRows.empty() && s.w.windowState() == TaskState::PutBack);

    CommandWorld stop;                                                               // the second one does not go: the first stays, and can go back
    stop.cubase.commands[2].name = "Quantize Ends";
    stop.cubase.commands[2].can = false;
    stop.run("[" + stop.runs("MIDI/Quantize") + "," + stop.runs("MIDI/Quantize Ends") + "]");
    CHECK(stop.result()["state"].str() == "stopped" && stop.stepState(0) == "done" && stop.stepState(1) == "refused" && stop.cubase.track("Bass 2"));
    stop.putBack();
    CHECK(stop.cubase.track("Bass"));
}

} // namespace

void commandTests()
{
    searching();
    notRun();
    inTheEditHistory();
    inTheMixConsoleHistory();
    withoutAnEntry();
    whatCubaseSays();
    theFocus();
    lateRows();
    several();
}
