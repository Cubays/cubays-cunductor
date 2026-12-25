#include "chain_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;

std::string move(const std::string& plugin, int slot) { return kindStep("insert.move", "'plugin':'" + plugin + "','slot':" + std::to_string(slot)); }

// A compressor behind an EQ, and a reverb further down.
struct Rack : ChainWorld {
    uint64_t vox, eq, comp, verb;
    Rack() : vox(cubase.addTrack(C::kAudio, "Vox")), eq(cubase.addInsert(vox, 0, "EQ")), comp(cubase.addInsert(vox, 1, "Comp")), verb(cubase.addInsert(vox, 3, "Verb")) {}
    std::string idOf(uint64_t device) { return host::pluginId(device); }
    // The names of the slots up to the last used one, "-" for an empty one.
    std::string order()
    {
        std::string s;
        int last = -1;
        for (const C::Device& d : cubase.devices) last = std::max(last, d.slot);
        for (int i = 0; i <= last; ++i) s += (i ? "," : "") + (cubase.device(vox, i) ? cubase.device(vox, i)->name : std::string("-"));
        return s;
    }
};

void movesAndPutsBack()
{
    Rack s;
    s.run("[" + move(s.idOf(s.comp), 1) + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.order() == "Comp,EQ,-,Verb" && !s.cubase.mixed && s.cubase.rows.empty());
    CHECK(s.w.shown.steps[0].title == "Slot on Vox / Comp (insert 2)" || s.w.shown.steps[0].summary == "Insert 2 to Insert 1");
    CHECK(s.step(0)["now"].str() == "Insert 1" && s.step(0)["crossed_fader"].isNull());
    s.putBack();                                        // the order from before, not Cubase's Undo of a move
    CHECK(s.w.windowState() == TaskState::PutBack && s.order() == "EQ,Comp,-,Verb" && !s.cubase.mixed);

    Rack two;                                           // two moves of one task go back in turn
    two.run("[" + move(two.idOf(two.verb), 1) + "," + move(two.idOf(two.eq), 4) + "]");
    CHECK(two.w.windowState() == TaskState::Done && two.order() == "Verb,-,Comp,EQ");
    two.putBack();
    CHECK(two.w.windowState() == TaskState::PutBack && two.order() == "EQ,Comp,-,Verb");

    Rack with;                                          // with a step that goes back by Cubase's Undo in the same task
    with.run("[{'kind':'track.rename','track':'" + with.track("Vox") + "','name':'Lead'}," + move(with.idOf(with.comp), 1) + "]");
    CHECK(with.w.windowState() == TaskState::Done && with.cubase.rows.size() == 1);
    with.putBack();
    CHECK(with.w.windowState() == TaskState::PutBack && with.cubase.track("Vox") && with.order() == "EQ,Comp,-,Verb");
}

void hisLaterMoves()
{
    Rack s;
    s.run("[" + move(s.idOf(s.comp), 1) + "]");
    s.cubase.device(s.vox, 3)->slot = 6;                // he drags another one away
    s.putBack();
    CHECK(s.stepState(0) == "changed_since" && s.order() == "Comp,EQ,-,-,-,-,Verb");

    Rack back;                                          // he has put them back himself
    back.run("[" + move(back.idOf(back.comp), 1) + "]");
    back.cubase.device(back.vox, 0)->slot = 9;
    back.cubase.device(back.vox, 1)->slot = 0;
    back.cubase.device(back.vox, 9)->slot = 1;
    back.later();                                       // nothing is left to take back
    CHECK(back.stepState(0) == "put_back" && back.order() == "EQ,Comp,-,Verb");
}

void refusals()
{
    Rack s;
    CHECK(s.refused("[" + move(s.idOf(s.comp), 2) + "]") == "no_change: \"Comp\" is in slot 2 already.");
    CHECK(s.refused("[" + move(s.idOf(s.comp), 17) + "]") == "no_slot: The track has the insert slots 1 to 16.");
    CHECK(s.refused("[" + move(s.idOf(s.comp), 0) + "]").starts_with("no_slot: "));
    CHECK(s.refused("[" + move(s.idOf(s.comp), 1) + "," + move(s.idOf(s.comp), 3) + "]").starts_with("twice: "));
    CHECK(s.refused("[" + kindStep("insert.move", "'plugin':'" + s.idOf(s.comp) + "'") + "]").starts_with("bad_step: "));
    s.instrument("Keys", "Vital", "x");
    CHECK(s.refused("[" + move(s.pluginIdOf(s.cubase.track("Keys")->handle), 1) + "]").starts_with("wrong_kind: "));

    Rack old;                                           // a core that cannot move says so
    host::stop();
    old.cubase.noMoves = true;
    CHECK(host::start(host::table()).empty());
    CHECK(old.refused("[" + move(old.idOf(old.comp), 1) + "]") == "unavailable: This cannot be done here: this Cubays core cannot move inserts.");
}

std::string add(const std::string& track, const std::string& more = "") { return kindStep("insert.add", "'track':'" + track + "','effect':'Echo'" + more); }
std::string onPlugin(const std::string& kind, const std::string& plugin, const std::string& more = "") { return kindStep(kind, "'plugin':'" + plugin + "'" + more); }

// A move and a step on a slot in one task: it works on the order at that time, or nothing at all is done.
void withSlotSteps()
{
    {
        Rack s;                                         // behind a move the slot numbers are others: refused
        const std::string moved = move(s.idOf(s.comp), 1);
        const std::string why = "after_move: An earlier step of this task moves an insert of \"Vox\", which changes its slot numbers. Put this step before the "
                                "insert.move, or send it in a second task, with what cunductor_project shows then.";
        for (const std::string& then : { add(s.track("Vox"), ",'slot':2"), add(s.track("Vox")), onPlugin("insert.remove", s.idOf(s.eq)),
                                         onPlugin("insert.remove", s.idOf(s.comp)), onPlugin("insert.replace", s.idOf(s.verb), ",'effect':'Echo'") })
            CHECK(s.refused("[" + moved + "," + then + "]") == why && s.order() == "EQ,Comp,-,Verb");
        s.cubase.addTrack(C::kAudio, "Gtr");            // another track has its own numbers
        s.run("[" + moved + "," + add(s.track("Gtr"), ",'slot':2") + "]");
        CHECK(s.w.windowState() == TaskState::Done && s.order() == "Comp,EQ,-,Verb" && s.cubase.device(s.cubase.track("Gtr")->handle, 1));
    }
    {
        Rack s;                                         // the bypass goes by the plug-in, in both orders
        s.run("[" + move(s.idOf(s.comp), 1) + "," + onPlugin("insert.bypass", s.idOf(s.comp), ",'bypass':true") + "]");
        CHECK(s.w.windowState() == TaskState::Done && s.order() == "Comp,EQ,-,Verb" && s.cubase.device(s.vox, 0)->bypassed && !s.cubase.mixed);
        s.putBack();
        CHECK(s.w.windowState() == TaskState::PutBack && s.order() == "EQ,Comp,-,Verb" && !s.cubase.device(s.vox, 1)->bypassed);
        s.run("[" + onPlugin("insert.bypass", s.idOf(s.eq), ",'bypass':true") + "," + move(s.idOf(s.eq), 3) + "]");
        CHECK(s.w.windowState() == TaskState::Done && s.order() == "-,Comp,EQ,Verb" && s.cubase.device(s.vox, 2)->bypassed);
        s.putBack();
        CHECK(s.w.windowState() == TaskState::PutBack && s.order() == "EQ,Comp,-,Verb" && !s.cubase.device(s.vox, 0)->bypassed);
    }
    {
        Rack s;                                         // before a move: the slot numbers are those he sees
        s.run("[" + add(s.track("Vox"), ",'slot':3") + "," + move(s.idOf(s.verb), 1) + "]");
        CHECK(s.w.windowState() == TaskState::Done && s.order() == "Verb,EQ,Comp,Echo");
        s.putBack();
        CHECK(s.w.windowState() == TaskState::PutBack && s.order() == "EQ,Comp,-,Verb");
    }
    {
        Rack s;                                         // the put back loads the removed one anew, then finds the order
        s.run("[" + onPlugin("insert.remove", s.idOf(s.comp)) + "," + move(s.idOf(s.verb), 1) + "]");
        CHECK(s.w.windowState() == TaskState::Done && s.order() == "Verb,EQ");
        s.putBack();
        CHECK(s.w.windowState() == TaskState::PutBack && s.order() == "EQ,Comp,-,Verb");
    }
    {
        Rack s;
        const std::string why = "twice: An earlier step of this task takes \"Comp\" out.";
        CHECK(s.refused("[" + onPlugin("insert.remove", s.idOf(s.comp)) + "," + move(s.idOf(s.comp), 1) + "]") == why);
        CHECK(s.refused("[" + onPlugin("insert.replace", s.idOf(s.comp), ",'effect':'Echo'") + "," + move(s.idOf(s.comp), 1) + "]") == why && s.order() == "EQ,Comp,-,Verb");
    }
}

// Two tasks of a round, the second as the refusal asks for it. Put back takes the later one first, and the move still finds its
// plug-ins although one of them is there anew.
void acrossTasks()
{
    Rack s;
    s.w.goesOn = true;
    s.run("[" + move(s.idOf(s.comp), 1) + "]");
    s.run("[" + onPlugin("insert.remove", s.idOf(s.comp)) + "]");
    CHECK(s.order() == "-,EQ,-,Verb");
    s.w.goesOn = false;
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.order() == "EQ,Comp,-,Verb");

    Rack two;                                           // two of one kind that he has swapped are not as they were left
    two.cubase.addInsert(two.vox, 4, "EQ");
    two.run("[" + move(two.idOf(two.comp), 1) + "]");
    std::swap(two.cubase.device(two.vox, 1)->slot, two.cubase.device(two.vox, 4)->slot);
    two.putBack();
    CHECK(two.stepState(0) == "changed_since" && two.order() == "Comp,EQ,-,Verb,EQ");
}

// On an output, whatever he sees of Cubase's Input/Output folder in the track list.
void outOfSight()
{
    for (const bool hidden : { false, true }) {
        Rack s;
        const uint64_t io = s.cubase.addTrack(C::kFolder, "Input/Output");
        C::Track &folder = *s.cubase.track(io), &out = *s.cubase.track(s.vox);
        folder.system = out.system = true;
        folder.closed = !hidden, folder.hidden = hidden;
        out.folder = io;
        std::rotate(s.cubase.tracks.begin(), s.cubase.tracks.end() - 1, s.cubase.tracks.end());
        s.cubase.turn();
        const auto now = host::readTrack(s.vox);
        CHECK(now && now->hidden == hidden && now->inClosedFolder == !hidden);
        s.run("[{'kind':'insert.add','track':'" + s.track("Vox") + "','effect':'Echo','slot':3}," + onPlugin("insert.bypass", s.idOf(s.eq), ",'bypass':true") + "]");
        CHECK(s.w.windowState() == TaskState::Done && s.order() == "EQ,Comp,Echo,Verb" && s.cubase.device(s.vox, 0)->bypassed);
        s.run("[" + move(s.idOf(s.comp), 5) + "]");
        CHECK(s.w.windowState() == TaskState::Done && s.order() == "EQ,-,Echo,Verb,Comp");
        s.run("[" + onPlugin("insert.remove", s.idOf(s.verb)) + "]");
        CHECK(s.w.windowState() == TaskState::Done && s.order() == "EQ,-,Echo,-,Comp");
    }
}

// Why a plug-in is in no insert goes by what it is.
void inNoInsert()
{
    Rack s;
    const uint64_t bass = s.instrument("Bass", "Vital", "a");
    CHECK(s.refused("[" + move(s.pluginIdOf(bass), 1) + "]") == "wrong_kind: \"Vital\" is an instrument and in no insert. instrument.set puts another one in its place.");
    std::erase_if(s.cubase.listed, [&](const C::Track& t) { return t.handle == s.vox; });      // its track cannot be told
    CHECK(s.refused("[" + move(s.idOf(s.comp), 1) + "]") == "wrong_kind: \"Comp\" is in no insert that Cubase tells of.");
}

} // namespace

void insertMoveTests()
{
    outOfSight();
    inNoInsert();
    movesAndPutsBack();
    hisLaterMoves();
    refusals();
    withSlotSteps();
    acrossTasks();
}
