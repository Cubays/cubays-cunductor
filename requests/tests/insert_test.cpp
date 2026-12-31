#include "cunductor/insert_order.h"
#include "chain_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;

std::string add(const std::string& track, const std::string& effect, const std::string& more = "") { return kindStep("insert.add", "'track':'" + track + "','effect':'" + effect + "'" + more); }

void adds()
{
    ChainWorld s;
    const uint64_t vox = s.cubase.addTrack(C::kAudio, "Vox");
    s.cubase.addInsert(vox, 1, "Echo");
    const std::string t = s.track("Vox");
    s.run("[" + add(t, "Plain EQ") + "," + add(t, "Echo") + "," + add(t, "Plain EQ", ",'slot':8") + "," + kindStep("mix.set", "'track':'" + t + "','volume':'-6'") + "]");
    CHECK(s.w.windowState() == TaskState::Done && !s.cubase.mixed && s.cubase.device(vox, 0)->name == "Plain EQ" && s.cubase.device(vox, 2)->name == "Echo" && s.cubase.device(vox, 7)->name == "Plain EQ");
    CHECK(s.w.shown.steps[1].title == "Insert 3 on Vox" && s.w.shown.steps[1].summary == "Echo" && s.w.totals().find("3 new insert plug-ins") != std::string::npos && s.step(1)["id"].str() == s.pluginIdOf(vox, 2));
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.cubase.devices.size() == 1 && s.cubase.device(vox, 1) && !s.cubase.mixed);

    CHECK(s.refused("[" + add(t, "Echo", ",'slot':2") + "]").starts_with("slot_taken: ") && s.refused("[" + add(t, "Echo", ",'slot':17") + "]") == "no_slot: The track has the insert slots 1 to 16.");
    CHECK(s.refused("[" + add(t, "Echo", ",'slot':1") + "," + add(t, "Echo", ",'slot':1") + "]").starts_with("slot_taken: "));
    CHECK(s.refused("[" + add(t, "Vital") + "]") == "no_such_plugin: No effect is called \"Vital\"." && s.refused("[" + add(t, "Plain") + "]").ends_with("\"choices\" has some with these words."));
    s.cubase.addTrack(C::kMidi, "Keys");
    CHECK(s.refused("[" + add(s.track("Keys"), "Echo") + "]").starts_with("no_slot: "));
    for (int i = 0; i < 16; ++i)
        if (!s.cubase.device(vox, i)) s.cubase.addInsert(vox, i, "Echo");
    CHECK(s.refused("[" + add(t, "Echo") + "]") == "no_slot: All 16 insert slots of the track are in use.");
}

// A matching name and preset in the same slot can belong to a different instance.
void anotherInstance()
{
    for (const bool moved : { false, true }) {
        ChainWorld s;
        const uint64_t vox = s.cubase.addTrack(C::kAudio, "Vox");
        const uint64_t channel = s.cubase.track(vox)->channel;
        s.run("[" + add(s.track("Vox"), "Echo") + "]");
        const uint64_t first = s.cubase.device(vox, 0)->id;
        if (moved)
            CHECK(host::moveInsert(channel, 0, 1, first, false).how == host::ChainWritten::How::Done);
        else
            CHECK(host::removePlugin(channel, 0, first).how == host::ChainWritten::How::Done);
        s.settle();
        const auto other = host::loadPlugin(channel, 0, { "ID Echo", 0 });
        CHECK(other.how == host::ChainWritten::How::Done && other.device && other.device != first);
        s.settle();
        s.putBack();
        CHECK(s.cubase.device(vox, 0) && s.cubase.device(vox, 0)->id == other.device);
        CHECK(s.stepState(0) == "changed_since");
        CHECK(s.step(0)["why"].str() == "A different instance of \"Echo\" is in the slot now.");
        if (moved) CHECK(s.cubase.device(vox, 1) && s.cubase.device(vox, 1)->id == first);
    }
}

void replacesAndRemoves()
{
    ChainWorld s;
    const uint64_t vox = s.cubase.addTrack(C::kAudio, "Vox");
    s.cubase.addInsert(vox, 0, "Echo");
    s.cubase.addInsert(vox, 3, "Echo");
    s.cubase.device(vox, 0)->state = "short";
    s.cubase.device(vox, 3)->state = "long";
    s.cubase.device(vox, 3)->on = false;
    s.cubase.device(vox, 3)->bypassed = true;
    const std::string replace = kindStep("insert.replace", "'plugin':'" + s.pluginIdOf(vox, 0) + "','effect':'Plain EQ'"), remove = kindStep("insert.remove", "'plugin':'" + s.pluginIdOf(vox, 3) + "'");
    s.run("[" + replace + "," + remove + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.device(vox, 0)->name == "Plain EQ" && !s.cubase.device(vox, 3) && !s.cubase.mixed);
    CHECK(s.w.shown.steps[0].summary == "Echo to Plain EQ" && s.w.shown.steps[1].summary == "Echo to empty" && s.w.shown.steps[1].effect == Effect::Delete);
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.cubase.device(vox, 0)->state == "short" && s.cubase.device(vox, 0)->on && !s.cubase.device(vox, 0)->bypassed);
    CHECK(s.cubase.device(vox, 3)->state == "long" && !s.cubase.device(vox, 3)->on && s.cubase.device(vox, 3)->bypassed && !s.cubase.mixed);

    // He has put something else into the slot since: that stays.
    s.settle();
    s.run("[" + kindStep("insert.remove", "'plugin':'" + s.pluginIdOf(vox, 3) + "'") + "]");
    s.cubase.addInsert(vox, 3, "Plain EQ");
    s.putBack();
    CHECK(s.stepState(0) == "changed_since" && s.cubase.device(vox, 3)->name == "Plain EQ" && s.step(0)["why"].str() == "\"Plain EQ\" is in the slot now.");

    CHECK(s.refused("[" + kindStep("insert.replace", "'plugin':'" + s.pluginIdOf(vox, 3) + "','effect':'Plain EQ'") + "]").starts_with("no_change: ") && s.refused("[" + remove + "]").starts_with("gone: "));
    const std::string one = kindStep("insert.remove", "'plugin':'" + s.pluginIdOf(vox, 3) + "'");
    CHECK(s.refused("[" + one + "," + one + "]").starts_with("twice: "));
    s.instrument("Lead", "Vital", "x");
    CHECK(s.refused("[" + kindStep("insert.remove", "'plugin':'" + s.pluginIdOf(s.cubase.track("Lead")->handle) + "'") + "]").starts_with("wrong_kind: "));
}

// Bypassed, and in a later task of the round the plug-in went: both go back.
void bypassedThenRemoved()
{
    ChainWorld s;
    const uint64_t vox = s.cubase.addTrack(C::kAudio, "Vox");
    s.cubase.addInsert(vox, 0, "Echo");
    s.w.goesOn = true;
    s.run("[" + kindStep("insert.bypass", "'plugin':'" + s.pluginIdOf(vox, 0) + "','bypass':true") + "]");
    s.run("[" + kindStep("insert.remove", "'plugin':'" + s.pluginIdOf(vox, 0) + "'") + "]");
    s.w.finish();
    CHECK(!s.cubase.device(vox, 0));
    s.putBack();
    CHECK(s.cubase.device(vox, 0) && !s.cubase.device(vox, 0)->bypassed && s.w.heading() == "Put back");
}

// The curves of a plug-in go with it: put back writes them to the one it loads, with Read as it was, and names what stays away.
void curvesComeBack()
{
    {
        ChainWorld s;
        const uint64_t vox = s.cubase.addTrack(C::kAudio, "Vox");
        s.cubase.addInsert(vox, 0, "Echo");
        const uint64_t was = s.cubase.device(vox, 0)->id;
        s.cubase.device(vox, 0)->automated = true;
        s.cubase.track(vox)->curves.push_back({ 6, was, 0, 7, { { 0, 0.25 }, { 8, 0.75 } } });
        s.cubase.readOn.insert("plug-in " + std::to_string(was));
        s.run("[" + kindStep("insert.remove", "'plugin':'" + s.pluginIdOf(vox, 0) + "'") + "]");
        const std::string note = "Its automation goes with it. Put back writes it again";
        CHECK(s.w.shown.steps[0].note == note && s.step(0)["note"].str() == note && !s.cubase.device(vox, 0) && s.cubase.track(vox)->curves.empty());

        s.w.desk->goBack(kStudio, "r1");
        for (int i = 0; i < 100 && !(*s.w.desk->backResult("r1"))["over"].boolOr(false); ++i) s.w.run(), s.later();
        const Json back = *s.w.desk->backResult("r1");
        const auto* now = s.cubase.device(vox, 0);
        const auto& curves = s.cubase.track(vox)->curves;
        CHECK(now && now->id != was && curves.size() == 1 && curves[0].device == now->id && curves[0].param == 7 && s.cubase.readOn.count("plug-in " + std::to_string(now->id)));
        CHECK(curves.size() == 1 && curves[0].points.size() == 2 && curves[0].points[0].value == 0.25 && curves[0].points[1].at == 8);
        CHECK(back["over"].boolOr(false) && back["went_back"].intOr(0) == 1 && back["held_back"].items().empty() && !back.has("remarks"));
    }

    // Cubase says it is automated, but no curve of it is found to keep: that is named too.
    ChainWorld s;
    const uint64_t vox = s.cubase.addTrack(C::kAudio, "Vox");
    s.cubase.addInsert(vox, 0, "Echo");
    s.cubase.device(vox, 0)->automated = true;
    s.run("[" + kindStep("insert.remove", "'plugin':'" + s.pluginIdOf(vox, 0) + "'") + "]");
    s.w.desk->goBack(kStudio, "r1");
    for (int i = 0; i < 100 && !(*s.w.desk->backResult("r1"))["over"].boolOr(false); ++i) s.w.run(), s.later();
    const Json back = *s.w.desk->backResult("r1");
    CHECK(back["remarks"].items().size() == 1 && back["remarks"].items()[0]["why"].str() == "Echo is back in its place, but not its automation");
}

void bypasses()
{
    ChainWorld s;
    const uint64_t vox = s.cubase.addTrack(C::kAudio, "Vox");
    s.cubase.addInsert(vox, 0, "Echo");
    const auto bypass = [&](const char* on) { return "[" + kindStep("insert.bypass", "'plugin':'" + s.pluginIdOf(vox, 0) + "','bypass':" + on) + "]"; };
    s.run(bypass("true"));
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.device(vox, 0)->bypassed && s.w.shown.steps[0].summary == "Off to On" && s.step(0)["now"].str() == "On");
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && !s.cubase.device(vox, 0)->bypassed && !s.cubase.mixed);
    CHECK(s.refused(bypass("false")).starts_with("no_change: ") && s.refused(bypass("'x'")).starts_with("bad_step: "));
    s.run(bypass("true"));
    s.cubase.device(vox, 0)->bypassed = false;              // his click
    CHECK(!s.w.press("Put back") && s.w.windowState() == TaskState::PutBack);

    s.cubase.device(vox, 0)->on = false;                    // switched off, which is not bypassed
    CHECK(s.refused(bypass("false")).starts_with("insert_off: \"Echo\" is switched off, so"));
    s.run(bypass("true"));
    CHECK(s.cubase.device(vox, 0)->bypassed && s.step(0)["switched_off"].str().find("is switched off") != std::string::npos);
    CHECK(s.refused(bypass("true")).starts_with("insert_off: "));
}

// The switch of the slot: the plug-in stays the same one, with its settings and its bypass.
void switches()
{
    ChainWorld s;
    const uint64_t vox = s.cubase.addTrack(C::kAudio, "Vox");
    const uint64_t echo = s.cubase.addInsert(vox, 0, "Echo"), comp = s.cubase.addInsert(vox, 1, "Comp");
    const auto turn = [&](int slot, const char* on) { return kindStep("insert.switch", "'plugin':'" + s.pluginIdOf(vox, slot) + "','on':" + on); };
    CHECK(s.refused("[" + turn(0, "true") + "]").starts_with("no_change: ") && s.refused("[" + turn(0, "'off'") + "]").starts_with("bad_step: "));
    CHECK(s.refused("[" + turn(0, "false") + "," + turn(0, "true") + "]").starts_with("twice: "));

    s.run("[" + turn(0, "false") + "," + turn(1, "false") + "]");       // two at once
    CHECK(s.w.windowState() == TaskState::Done && s.w.shown.steps[0].summary == "On to Off" && s.step(1)["now"].str() == "Off" && !s.cubase.mixed);
    CHECK(s.cubase.device(vox, 0)->id == echo && s.cubase.device(vox, 1)->id == comp && !s.cubase.device(vox, 0)->on && !s.cubase.device(vox, 1)->on && !s.cubase.device(vox, 0)->bypassed);
    s.settle();
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.cubase.device(vox, 0)->on && s.cubase.device(vox, 1)->on && !s.cubase.mixed);

    s.settle();
    s.run("[" + turn(0, "false") + "]");
    s.cubase.device(vox, 0)->on = true;                     // his click
    CHECK(!s.w.press("Put back") && s.w.windowState() == TaskState::PutBack);

    s.settle();
    s.cubase.device(vox, 0)->on = false;
    s.cubase.device(vox, 0)->bypassed = true;
    s.run("[" + turn(0, "true") + "]");
    CHECK(s.cubase.device(vox, 0)->on && s.cubase.device(vox, 0)->bypassed && s.step(0)["bypassed"].str().find("insert.bypass ends that") != std::string::npos);
    CHECK(s.refused("[" + turn(0, "true") + "]").find("insert.bypass ends that") != std::string::npos);
}

} // namespace

void insertTests()
{
    adds();
    anotherInstance();
    replacesAndRemoves();
    bypasses();
    switches();
    bypassedThenRemoved();
    curvesComeBack();
}
