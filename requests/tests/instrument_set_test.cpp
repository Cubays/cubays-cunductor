#include "chain_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;

std::string on(const std::string& track, const std::string& instrument, const std::string& more = "") { return kindStep("instrument.set", "'track':'" + track + "','instrument':'" + instrument + "'" + more); }

// A new track, an instrument with a sound on it, and notes for it, in one task.
void newTrack()
{
    ChainWorld s;
    s.cubase.addTrack(C::kFx, "Hall");
    s.run("[{'kind':'track.create','type':'instrument','name':'Bass','as':'$b'}," + on("$b", "Vital", ",'sound':'" + s.soundIdOf("Warm Bass") + "'") +
          ",{'kind':'part.create','track':'$b','bar':1,'bars':2,'as':'$p'},{'kind':'notes.write','part':'$p','notes':[[36,1,1,1,100]]},"
          + kindStep("insert.add", "'track':'$b','effect':'Echo'") + "," + kindStep("send.set", "'track':'$b','to':'Hall','level':'-12 dB'") + ",{'kind':'mix.set','track':'$b','pan':'L20'}]");
    const uint64_t bass = s.cubase.track("Bass")->handle;
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.loads == 2 && !s.cubase.mixed && s.cubase.device(bass)->preset == "Warm Bass");
    CHECK(s.cubase.track("Bass")->parts.begin()->second.notes.size() == 1 && s.cubase.device(bass, 0)->name == "Echo" && s.cubase.channel(bass).sends[0].on);
    const Change& t = s.w.shown.steps[1];
    CHECK(t.title == "Instrument on Bass (new)" && t.summary == "Vital, sound Warm Bass" && t.effect == Effect::Create && t.note.empty());
    CHECK(s.step(1)["now"].str() == "Vital, sound Warm Bass" && s.step(1)["id"].str() == s.pluginIdOf(bass) && s.w.totals().find("1 new instrument") != std::string::npos && !s.w.shown.steps[0].note.size());
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.cubase.tracks.size() == 1 && s.cubase.devices.empty() && !s.cubase.mixed);
}

void inPlaceOfAnother()
{
    ChainWorld s;
    const uint64_t t = s.instrument("Lead", "Retrologue", "his patch", "Dark");
    s.cubase.device(t)->bypassed = true;
    s.run("[" + on(s.track("Lead"), "i-" + presets::test::kVitalClass) + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.device(t)->name == "Vital" && !s.cubase.device(t)->bypassed);
    CHECK(s.w.shown.steps[0].summary == "Retrologue to Vital" && s.w.shown.steps[0].note.empty() && s.w.shown.steps[0].effect == Effect::Change);
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.cubase.device(t)->name == "Retrologue" && s.cubase.device(t)->state == "his patch" && s.cubase.device(t)->preset == "Dark" && s.cubase.device(t)->bypassed);

    // His Undo takes the whole track, and a third plug-in in the slot is his.
    s.run("[{'kind':'track.create','type':'instrument','name':'New','as':'$n'}," + on("$n", "Vital") + "]");
    s.cubase.undo();
    s.later();
    CHECK(s.stepState(0) == "put_back" && s.stepState(1) == "put_back");
    s.run("[" + on(s.track("Lead"), "Vital") + "]");
    s.cubase.device(t)->identity = "ID third";
    s.cubase.device(t)->name = "Third";
    s.later();
    CHECK(s.stepState(0) == "done");
    s.putBack();
    CHECK(s.stepState(0) == "changed_since" && s.step(0)["why"].str() == "\"Third\" is in the slot now.");
    s.cubase.device(t)->identity = s.kind("Retrologue").identity;
    s.cubase.device(t)->name = "Retrologue";
    s.cubase.device(t)->automated = false;

    // He has worked with the new one since: it stays, with a reason; when he has gone back himself, there is nothing to do.
    s.run("[" + on(s.track("Lead"), "vital") + "]");
    s.cubase.device(t)->state = ChainWorld::vital("Init", 99);
    s.putBack();
    CHECK(s.cubase.device(t)->name == "Vital" && s.stepState(0) == "changed_since" && s.step(0)["why"].str() == "The settings of Vital were changed.");
    s.cubase.device(t)->state = ChainWorld::vital("Init", 60);
    s.putBack();
    CHECK(s.cubase.device(t)->name == "Retrologue" && s.w.windowState() == TaskState::PutBack);

    // Its automation and the like come back with no load, and he reads that before.
    s.cubase.device(t)->automated = true;
    s.propose("[" + on(s.track("Lead"), "Vital") + "]");
    CHECK(s.w.shown.steps[0].note.starts_with("Its automation goes with it") && s.w.shown.steps[0].warning.empty());
    s.cubase.device(t)->identity = "ID other";              // he put another one there before the click
    s.cubase.device(t)->id += 5000;
    s.w.click();
    CHECK(s.cubase.device(t)->name == "Retrologue" && s.stepState(0) != "done" && s.w.said().find("\"Retrologue\" is in the slot now") != std::string::npos);
}

void doesNotCome()
{
    ChainWorld s;
    const uint64_t t = s.instrument("Lead", "Retrologue", "his patch");
    s.kind("Vital").breaks = true;
    s.run("[" + on(s.track("Lead"), "Vital") + "," + kindStep("mix.set", "'track':'" + s.track("Lead") + "','volume':'-6'") + "]");
    CHECK(s.cubase.device(t)->name == "Retrologue" && s.cubase.device(t)->state == "his patch" && s.stepState(0) == "refused" && s.cubase.channel(t).volume == 0);
    CHECK(s.step(0)["why"].str() == "Cubase could not start the plug-in. Retrologue is back in its place.");

    const uint64_t empty = s.cubase.addTrack(C::kInstrument, "Empty");
    s.run("[" + on(s.track("Empty"), "Vital") + "]");
    CHECK(!s.cubase.device(empty) && s.stepState(0) == "not_confirmed" && !s.w.offers("Put back"));

    s.kind("Vital").breaks = false;
    s.cubase.device(t)->silent = true;                      // nothing could bring that one back: it stays
    s.run("[" + on(s.track("Lead"), "Vital") + "]");
    CHECK(s.cubase.device(t)->name == "Retrologue" && s.stepState(0) == "refused" && s.step(0)["why"].str() == "Retrologue does not give its settings, so it could not be put back.");

    s.cubase.device(t)->missing = true;                     // not on this computer: nothing to keep, and he reads that
    s.run("[" + on(s.track("Lead"), "Vital") + "]");
    CHECK(s.cubase.device(t)->name == "Vital" && s.stepState(0) == "done" && !s.w.offers("Put back") && s.w.shown.steps[0].note.starts_with("Lost: "));
}

// The new one does not start, and the old one does not come back whole either: what is kept of it goes in with Put back.
void oldOneDoesNotComeBack()
{
    ChainWorld s;
    const uint64_t t = s.instrument("Lead", "Retrologue", "his patch");
    s.cubase.device(t)->automated = true;
    s.kind("Vital").breaks = true;
    s.run("[" + on(s.track("Lead"), "Vital") + "]");
    CHECK(s.step(0)["why"].str().starts_with("Cubase could not start the plug-in. Retrologue is back in its place, but not its automation"));

    s.kind("Retrologue").breaks = true;                     // nor this one: the slot is empty
    s.run("[" + on(s.track("Lead"), "Vital") + "]");
    CHECK(!s.cubase.device(t) && s.stepState(0) == "not_confirmed" && s.step(0)["why"].str() == "Cubase could not start the plug-in. Retrologue did not come back either");
    s.kind("Retrologue").breaks = false;
    s.putBack();
    CHECK(s.cubase.device(t) && s.cubase.device(t)->state == "his patch" && s.w.windowState() == TaskState::PutBack);

    s.kind("Retrologue").takes = C::Installed::Takes::Fails;        // it is there, without its settings
    s.run("[" + on(s.track("Lead"), "Vital") + "]");
    CHECK(s.cubase.device(t)->state == "init" && s.stepState(0) == "not_confirmed" && s.step(0)["why"].str().ends_with("Retrologue is back in its place, but without its settings"));
    s.putBack();
    CHECK(s.cubase.device(t)->state == "init" && s.stepState(0) != "put_back" && s.w.windowState() != TaskState::PutBack);
    s.kind("Retrologue").takes = C::Installed::Takes::All;
    s.putBack();
    CHECK(s.cubase.device(t)->state == "his patch" && s.w.windowState() == TaskState::PutBack);
}

// He puts another one into the slot after the last look and before the write, while the step waits for a menu to close.
void heIsQuicker()
{
    ChainWorld s;
    const uint64_t t = s.instrument("Lead", "Retrologue", "his patch");
    s.cubase.popup = 100000;
    s.propose("[" + on(s.track("Lead"), "Vital") + "]");
    CHECK(s.until("Waiting: a menu or a list is open in Cubase, or it is still busy with the last change."));
    s.cubase.device(t)->identity = "ID third";
    s.cubase.device(t)->name = "Third";
    s.cubase.device(t)->id += 5000;
    s.cubase.popup = 0;
    s.w.run();
    CHECK(s.cubase.device(t)->name == "Third" && s.step(0)["why"].str().find("\"Third\" is in the slot now") != std::string::npos);
}

// The colour does not show: the track has its instrument all the same, and both are told.
void theColourAlone()
{
    ChainWorld s;
    s.cubase.colorHidden = true;
    s.run("[{'kind':'track.create','type':'instrument','name':'Lead','as':'$t'},{'kind':'instrument.set','track':'$t','instrument':'Vital'},{'kind':'track.colour','track':'$t','colour':'red'}]");
    s.w.finish();
    s.later();
    const Json j = s.result();
    CHECK(j["state"].str() == "done" && j["reason"].str() == "not_all" && !j.has("failed_step") && s.stepState(1) == "done" && s.cubase.device(s.cubase.track("Lead")->handle));
    CHECK(s.stepState(2) == "not_confirmed" && s.step(2)["now"].str() == "default colour");
    CHECK(s.w.heading() == "Not all as asked" && s.w.stepMessage(2) == "Does not show in Cubase.");
}

void whatHeReads()
{
    ChainWorld s;
    s.cubase.addTrack(C::kInstrument, "Lead");
    s.cubase.popup = 4;
    s.propose("[" + on(s.track("Lead"), "Vital", ",'sound':'" + s.soundIdOf("Glass") + "'") + "]");
    CHECK(s.until("Loading Vital.") && s.cubase.loads == 0);
    CHECK(s.step(0)["state"].str() == "running" && s.step(0)["why"].str() == "Loading Vital. Cubase does not answer until it is there.");
    s.w.run();                                              // four times a menu was open
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.loads == 1 && s.step(0)["now"].str() == "Vital, sound Glass" && s.cubase.popup == 0);

    s.cubase.addTrack(C::kInstrument, "Keys");
    s.cubase.popup = 100000;
    s.propose("[" + on(s.track("Keys"), "Vital") + "]");
    CHECK(s.until("Waiting: a menu or a list is open in Cubase, or it is still busy with the last change."));
    CHECK(s.result()["waiting_for"].str().starts_with("a menu or a list is open"));
    CHECK(s.w.press("Stop"));
    s.w.run();
    CHECK(s.cubase.loads == 1 && s.stepState(0) != "done" && !s.w.offers("Put back"));
}

// The sound did not go in: the plug-in is there, and nobody is told anything else.
void withoutTheSound()
{
    ChainWorld s;
    const uint64_t t = s.cubase.addTrack(C::kInstrument, "Lead");
    s.kind("Vital").takes = C::Installed::Takes::Nothing;
    s.run("[" + on(s.track("Lead"), "Vital", ",'sound':'" + s.soundIdOf("Glass") + "'") + "]");
    CHECK(s.stepState(0) == "other_value" && s.step(0)["now"].str() == "Vital, without the sound" && !s.step(0)["why"].str().empty() && s.cubase.device(t)->name == "Vital");
    s.putBack();
    CHECK(!s.cubase.device(t) && s.w.windowState() == TaskState::PutBack);
}

// Written now, every value of the sound would become a curve: it waits, and the plug-in is loaded only once.
void whileAutomationIsWritten()
{
    ChainWorld s;
    const uint64_t t = s.cubase.addTrack(C::kInstrument, "Lead");
    s.kind("Vital").writes = s.cubase.playing = true;
    s.propose("[" + on(s.track("Lead"), "Vital", ",'sound':'" + s.soundIdOf("Glass") + "'") + "]");
    CHECK(s.until("Cubase is playing with automation Write on for Vital, so stop it, or switch Write off.") && s.cubase.loads == 1 && s.cubase.device(t)->preset.empty());
    s.cubase.playing = false;
    s.w.run();
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.loads == 1 && s.cubase.device(t)->preset == "Glass");

    // Nor does one come back with its settings.
    const uint64_t pad = s.instrument("Pad", "Retrologue", "his");
    s.cubase.playing = true;
    s.run("[" + on(s.track("Pad"), "Vital") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.device(pad)->name == "Vital");
    CHECK(s.w.press("Put back"));
    for (int i = 0; i < 20; ++i) s.tick();
    CHECK(s.w.message() == "Waiting: Cubase is playing with automation Write on for Vital, so stop it, or switch Write off." && s.cubase.device(pad)->name == "Vital");
    s.cubase.playing = false;
    s.w.run();
    CHECK(s.w.windowState() == TaskState::PutBack && s.cubase.device(pad)->name == "Retrologue" && s.cubase.device(pad)->state == "his");
}

// It goes on changing its settings for a moment after it was loaded, as Serum does. That is nobody's work.
void whileItSettles()
{
    ChainWorld s;
    const uint64_t t = s.cubase.addTrack(C::kInstrument, "Lead");
    s.propose("[" + on(s.track("Lead"), "Vital", ",'sound':'" + s.soundIdOf("Glass") + "'") + "]");
    CHECK(s.w.press("Apply"));
    for (int i = 0, changes = 0; i < 300 && s.w.windowState() != TaskState::Done; ++i) {
        s.tick();
        if (const auto* d = s.cubase.device(t); d && d->preset == "Glass" && changes < 14) s.cubase.device(t)->state = ChainWorld::vital("Glass", 90 - ++changes);
    }
    CHECK(s.w.windowState() == TaskState::Done && s.stepState(0) == "done");
    s.putBack();
    CHECK(!s.cubase.device(t) && s.w.windowState() == TaskState::PutBack);
}

void refusals()
{
    ChainWorld s;
    s.instrument("Lead", "Vital", ChainWorld::vital("Init", 60));
    s.instrument("Pad", "Retrologue", "x");
    s.cubase.addTrack(C::kAudio, "Vox");
    s.cubase.addTrack(C::kMidi, "Keys");
    const std::string lead = s.track("Lead"), pad = s.track("Pad");
    CHECK(s.refused("[" + on(lead, "Vital") + "]") == "no_change: \"Vital\" is on that track already.");
    CHECK(s.refused("[" + on(s.track("Vox"), "Vital") + "]").starts_with("no_slot: ") && s.refused("[" + on(s.track("Keys"), "Vital") + "]").starts_with("no_slot: "));
    CHECK(s.refused("[{'kind':'track.create','type':'midi','name':'M','as':'$m'}," + on("$m", "Vital") + "]").starts_with("no_slot: "));
    CHECK(s.refused("[" + on(pad, "Serum") + "]") == "no_such_plugin: No instrument is called \"Serum\".");
    CHECK(s.refused("[" + on(pad, "i-ID Echo") + "]").starts_with("wrong_kind: ") && s.refused("[" + on(pad, "i-nothing") + "]").starts_with("no_such_plugin: "));
    CHECK(s.refused("[" + on(lead, "Retrologue", ",'sound':'" + s.soundIdOf("Glass") + "'") + "]") == "other_plugin: The sound \"Glass\" is for Vital, not for Retrologue.");
    CHECK(s.refused("[" + on(pad, "Vital", ",'sound':'s-0000000000000001'") + "]").starts_with("no_such_sound: "));
    CHECK(s.refused("[" + on(pad, "Vital") + "," + on(pad, "Vital") + "]").starts_with("twice: ") && s.refused("[" + on("", "Vital") + "]").starts_with("bad_step: "));
    s.kind("Vital").off = true;
    CHECK(s.refused("[" + on(pad, "Vital") + "]").starts_with("plugin_off: "));
    CHECK(s.cubase.loads == 0);
}

} // namespace

void instrumentSetTests()
{
    newTrack();
    inPlaceOfAnother();
    doesNotCome();
    oldOneDoesNotComeBack();
    heIsQuicker();
    theColourAlone();
    whatHeReads();
    withoutTheSound();
    whileAutomationIsWritten();
    whileItSettles();
    refusals();
}
