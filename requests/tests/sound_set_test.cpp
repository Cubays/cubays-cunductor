#include "chain_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;

std::string sound(const std::string& where, const std::string& id) { return "[" + kindStep("sound.set", where + ",'sound':'" + id + "'") + "]"; }

void intoAnInstrument()
{
    ChainWorld s;
    const std::string mine = ChainWorld::vital("Mine", 33);
    const uint64_t t = s.instrument("Lead", "Vital", mine, "Mine");
    const std::string track = "'track':'" + s.track("Lead") + "'", plugin = "'plugin':'" + s.pluginIdOf(t) + "'", glass = s.soundIdOf("Glass");
    for (const std::string& where : { track, plugin }) {
        s.run(sound(where, glass));
        CHECK(s.w.windowState() == TaskState::Done && s.cubase.device(t)->preset == "Glass" && s.cubase.loads == 0 && s.step(0)["now"].str() == "Glass");
        CHECK(s.w.shown.steps[0].title == "Sound, Vital (instrument) on Lead" && s.w.shown.steps[0].summary == "Mine to Glass" && s.w.totals().find("1 sound changed") != std::string::npos);
        s.putBack();
        CHECK(s.w.windowState() == TaskState::PutBack && s.cubase.device(t)->state == mine && s.cubase.device(t)->preset == "Mine");
    }
    // instrument.set with the plug-in that is there already is the same thing.
    s.run("[" + kindStep("instrument.set", track + ",'instrument':'Vital','sound':'" + glass + "'") + "]");
    CHECK(s.cubase.loads == 0 && s.cubase.device(t)->preset == "Glass");
    s.cubase.device(t)->state = ChainWorld::vital("Glass", 12);      // he has turned a knob
    s.putBack();
    CHECK(s.stepState(0) == "changed_since" && s.cubase.device(t)->preset == "Glass");

    // Taken out and put back by him: another number, the same plug-in.
    s.propose(sound(track, s.soundIdOf("Warm")));
    s.cubase.device(t)->id += 5000;
    s.w.click();
    CHECK(s.cubase.device(t)->preset == "Warm Bass");
    s.propose(sound(track, glass));
    s.cubase.devices.clear();
    s.w.click();
    CHECK(s.stepState(0) != "done" && s.cubase.devices.empty());
}

// Most of it is there: that is a success with a note. And while automation is written nothing goes in, in either direction.
void partlyAndWaiting()
{
    ChainWorld s;
    const std::string mine = ChainWorld::vital("Mine", 33);
    const uint64_t t = s.instrument("Lead", "Vital", mine, "Mine");
    s.cubase.device(t)->reads = true;
    s.kind("Vital").converts = [](std::string& state) {
        const presets::State glass = presets::test::vitalNow(presets::test::with(presets::test::vitalDocument("Glass", "1.5.5", 90), "volume", 4000.0));
        state.assign(glass.component.begin(), glass.component.end());
    };
    s.run(sound("'track':'" + s.track("Lead") + "'", s.soundIdOf("Glass")));
    CHECK(s.stepState(0) == "done" && s.w.windowState() == TaskState::Done && s.step(0)["now"].str() == "Glass" && s.step(0)["why"].str().ends_with("Its automation Read is on: a value that has a curve follows the curve"));
    s.kind("Vital").converts = {};

    s.cubase.playing = s.cubase.device(t)->writes = true;
    s.w.log.clear();
    CHECK(s.w.press("Put back"));
    for (int i = 0; i < 20; ++i) {
        s.tick();
        CHECK(!i || s.w.message() == "Waiting: Cubase is playing with automation Write on for Vital, so stop it, or switch Write off.");      // all the time
    }
    CHECK(s.cubase.device(t)->preset == "Glass" && s.w.log.find("waiting, ") == s.w.log.rfind("waiting, "));
    s.cubase.device(t)->writes = false;
    s.w.run();
    CHECK(s.cubase.device(t)->state == mine && s.w.windowState() == TaskState::PutBack);
}

void notTaken()
{
    ChainWorld s;
    const uint64_t t = s.instrument("Lead", "Vital", ChainWorld::vital("Mine", 33), "Mine");
    s.kind("Vital").takes = C::Installed::Takes::Nothing;
    s.run(sound("'track':'" + s.track("Lead") + "'", s.soundIdOf("Glass")));
    CHECK(s.stepState(0) == "not_confirmed" && !s.step(0)["why"].str().empty() && s.cubase.device(t)->preset == "Mine");
}

void refusals()
{
    ChainWorld s;
    const uint64_t t = s.instrument("Pad", "Retrologue", "x"), lead = s.instrument("Lead", "Vital", ChainWorld::vital("Init", 60));
    s.cubase.addTrack(C::kInstrument, "Empty");
    s.cubase.addTrack(C::kAudio, "Vox");
    const std::string glass = s.soundIdOf("Glass"), on = "'track':'" + s.track("Lead") + "'";
    CHECK(s.refused(sound("'track':'" + s.track("Pad") + "'", glass)) == "other_plugin: The sound \"Glass\" is for Vital, not for Retrologue.");
    CHECK(s.refused(sound("'track':'" + s.track("Empty") + "'", glass)).starts_with("no_instrument: ") && s.refused(sound("'track':'" + s.track("Vox") + "'", glass)).starts_with("no_instrument: "));
    CHECK(s.refused(sound(on, "Glass")).starts_with("no_such_sound: ") && s.refused(sound(on + ",'plugin':'x'", glass)).starts_with("bad_step: "));
    s.sound("Pack/Broken.vital", "{\"author\":\"x\"");
    s.read();
    CHECK(s.refused(sound(on, s.soundIdOf("Broken"))).starts_with("sound_unusable: The sound \"Broken\" cannot be loaded: "));
    const std::string one = kindStep("sound.set", on + ",'sound':'" + glass + "'");
    CHECK(s.refused("[" + one + "," + one + "]").starts_with("twice: "));
    s.cubase.device(lead)->silent = true;
    CHECK(s.refused("[" + one + "]").starts_with("unreadable: ") && s.cubase.device(t)->state == "x");
}

} // namespace

void soundSetTests()
{
    intoAnInstrument();
    partlyAndWaiting();
    notTaken();
    refusals();
}
