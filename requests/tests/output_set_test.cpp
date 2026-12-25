#include "chain_world.h"

using namespace cunductor;
using namespace cunductor::requests;

void outputSetTests()
{
    using C = host::FakeCubase;
    ChainWorld s;
    const uint64_t vox = s.cubase.addTrack(C::kAudio, "Vox"), voices = s.cubase.addTrack(C::kGroup, "Voices");
    s.cubase.addTrack(C::kMidi, "Keys");
    const auto output = [&](const std::string& track, const std::string& to) { return kindStep("output.set", "'track':'" + track + "','to':'" + to + "'"); };
    s.run("[{'kind':'track.create','type':'instrument','name':'Vox 2','as':'$v'}," + output(s.track("Vox"), "Voices") + "," + output("$v", s.track("Voices")) + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.channel(vox).output.channel == voices && s.cubase.channel(s.cubase.track("Vox 2")->handle).output.name == "Voices" && !s.cubase.mixed);
    CHECK(s.w.shown.steps[1].title == "Output on Vox" && s.w.shown.steps[1].summary == "Stereo Out to Voices" && s.w.shown.steps[2].summary == "Voices" && s.step(1)["now"].str() == "Voices");
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.cubase.channel(vox).output.name == "Stereo Out" && !s.cubase.track("Vox 2"));

    s.run("[" + output(s.track("Vox"), "Voices") + "]");
    s.cubase.channel(vox).output = {};                      // he has cut it off since
    s.putBack();
    CHECK(s.stepState(0) == "changed_since" && s.cubase.channel(vox).output.name.empty());

    CHECK(s.refused("[" + output(s.track("Voices"), "Voices") + "]").starts_with("no_such_destination: ") && s.refused("[" + output(s.track("Keys"), "Voices") + "]").starts_with("no_output: "));
    CHECK(s.refused("[" + output(s.track("Vox"), "none") + "]") == "no_change: The track goes to \"No Bus\" already.");
    CHECK(s.refused("[" + output(s.track("Vox"), "Voices") + "," + output(s.track("Vox"), "Stereo Out") + "]").starts_with("twice: "));
}
