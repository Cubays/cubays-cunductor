// A step is "already so" only where no earlier step of its task says otherwise: here each would set a value back to what it
// is now, after another has set a new one.
#include "chain_world.h"
#include "cunductor/transport.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;

std::string pair(const std::string& first, const std::string& second) { return "[" + first + "," + second + "]"; }
bool twice(SongWorld& s, const std::string& first, const std::string& second)
{
    const std::string got = s.refused(pair(first, second));
    if (!got.starts_with("twice: ")) printf("  [%s]\n", got.c_str());
    return got.starts_with("twice: ");
}

void mixerAndRoutes()
{
    ChainWorld s;
    const uint64_t vox = s.cubase.addTrack(C::kAudio, "Vox");
    s.cubase.addTrack(C::kGroup, "Voices");
    s.cubase.addTrack(C::kFx, "Hall");
    s.cubase.channel(vox).volume = -3;
    const std::string of = "'track':'" + s.track("Vox") + "',";
    const auto mix = [&](const std::string& what) { return kindStep("mix.set", of + what); };
    CHECK(twice(s, mix("'volume':'-6'"), mix("'volume':'-3'")));
    CHECK(twice(s, mix("'pan':'L20'"), mix("'pan':'C'")));
    CHECK(twice(s, mix("'mute':true"), mix("'mute':false")));
    // A passed step holds nothing, so the one behind it is taken.
    s.run(pair(mix("'volume':'-3'"), mix("'volume':'-6'")));
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.channel(vox).volume == -6);
    s.w.finish();

    const auto output = [&](const char* to) { return kindStep("output.set", of + "'to':'" + to + "'"); };
    CHECK(twice(s, output("Voices"), output("Stereo Out")));

    const auto send = [&](const std::string& what) { return kindStep("send.set", of + "'send':1," + what); };
    s.run("[" + send("'to':'Hall','level':'-12'") + "]");
    s.w.finish();
    CHECK(twice(s, send("'level':'-6'"), send("'level':'-12'")));
    CHECK(twice(s, send("'on':false"), send("'on':true")));
}

void channelsThatMoveAlong()
{
    SongWorld s;
    const uint64_t a = s.cubase.addTrack(C::kAudio, "Vox 1"), b = s.cubase.addTrack(C::kAudio, "Vox 2"), vca = s.cubase.addTrack(C::kVca, "VCA");
    s.cubase.channel(vca).vca = true;
    s.cubase.links.push_back({ 1, { a, b }, vca });         // a VCA fader takes its members along
    const auto mix = [&](const char* track, const char* volume) { return kindStep("mix.set", "'track':'" + s.track(track) + "','volume':'" + volume + "'"); };
    CHECK(twice(s, mix("VCA", "-6"), mix("Vox 2", "0")));
}

void songAndTracks()
{
    ChainWorld s;
    const uint64_t a = s.cubase.addTrack(C::kAudio, "Vox"), b = s.cubase.addTrack(C::kAudio, "Gtr");
    // Of what the whole song has once each step knows how the ones before it leave it.
    s.run("[{'kind':'tempo.set','bpm':140},{'kind':'tempo.set','bpm':120}]");
    CHECK(s.stepState(0) == "done" && s.stepState(1) == "done" && s.cubase.bpm == 120);
    s.w.finish();

    const std::string vox = "'track':'" + s.track("Vox") + "',";
    const auto rename = [&](const char* name) { return kindStep("track.rename", vox + "'name':'" + name + "'"); };
    CHECK(twice(s, rename("Voice"), rename("Vox")));
    const auto colour = [&](const char* name) { return kindStep("track.colour", vox + "'colour':'" + name + "'"); };
    s.run("[" + colour("Red") + "]");
    s.w.finish();
    CHECK(twice(s, colour("Blue"), colour("Red")));

    // A track that this task makes may go between two.
    const std::string move = kindStep("track.move", vox + "'above':'" + s.track("Gtr") + "'");
    CHECK(s.refused("[" + move + "]").starts_with("no_change: "));
    CHECK(twice(s, "{'kind':'track.create','type':'midi','name':'New'}", move));
    CHECK(a && b);
}

void parts()
{
    SongWorld s;
    const uint64_t keys = s.cubase.addTrack(C::kMidi, "Keys");
    const uint64_t part = s.cubase.addPart(keys, 0, 16, "Line");
    s.cubase.addNote(part, { 0, 1, 60, 100, 0 });
    const std::string of = "'part':'" + host::partId(part) + "',";
    const auto rename = [&](const char* name) { return kindStep("part.rename", of + "'name':'" + name + "'"); };
    CHECK(twice(s, rename("Other"), rename("Line")));
    const auto move = [&](int bar) { return kindStep("part.move", of + "'bar':" + std::to_string(bar)); };
    CHECK(twice(s, move(9), move(1)));
    const auto mute = [&](const char* to) { return kindStep("part.mute", of + "'mute':" + to); };
    CHECK(twice(s, mute("true"), mute("false")));
    // Notes are looked at as the earlier steps leave them: back again is a change, and is made.
    const auto higher = [&](int by) { return kindStep("notes.change", of + "'transpose':" + std::to_string(by)); };
    s.run(pair(higher(2), higher(-2)));
    CHECK(s.result()["steps"].items().size() == 2 && s.stepState(1) == "done" && s.cubase.part(part)->notes.begin()->second.pitch == 60);
    s.w.finish();

    s.cubase.part(part)->controllers.push_back({ 0, 90.0 / 127, 1, 1 });
    const std::string copy = kindStep("part.copy", of + "'bar':9,'as':'$c'");
    CHECK(twice(s, copy, "{'kind':'controllers.write','part':'$c','controller':1,'from':[9,1],'to':[13,1]}"));

    // The version that is active now.
    s.run("[" + kindStep("version.create", "'track':'" + s.track("Keys") + "','copy':true") + "]");
    s.w.finish();
    const auto version = [&](int number) { return kindStep("version.switch", "'track':'" + s.track("Keys") + "','version':" + std::to_string(number)); };
    CHECK(twice(s, version(1), version(2)));
}

void plugins()
{
    ChainWorld s;
    const uint64_t lead = s.instrument("Lead", "Vital", ChainWorld::vital("Mine", 33), "Mine");
    const uint64_t vox = s.cubase.addTrack(C::kAudio, "Vox");
    s.cubase.addInsert(vox, 0, "Echo");
    const uint64_t eq = s.cubase.addInsert(vox, 1, "Plain EQ");

    const std::string on = "'track':'" + s.track("Lead") + "',";
    const auto instrument = [&](const std::string& name, const std::string& more = "") { return kindStep("instrument.set", on + "'instrument':'" + name + "'" + more); };
    CHECK(twice(s, instrument("Retrologue"), instrument("Vital")));
    CHECK(twice(s, instrument("Retrologue"), instrument("Vital", ",'sound':'" + s.soundIdOf("Glass") + "'")));

    const std::string parameter = "'plugin':'" + host::pluginsOf(lead).instrument->id + "','parameter':7,";
    s.run("[{'kind':'parameter.set'," + parameter + "'to':'60'}]");
    s.w.finish();
    const std::string asItIs = "{'kind':'parameter.set'," + parameter + "'to':'60'}";
    CHECK(twice(s, instrument("Retrologue"), asItIs));
    CHECK(twice(s, kindStep("sound.set", on + "'sound':'" + s.soundIdOf("Glass") + "'"), asItIs));

    const std::string second = "'plugin':'" + host::pluginId(eq) + "',";
    const auto replace = [&](const char* effect) { return kindStep("insert.replace", second + "'effect':'" + effect + "'"); };
    CHECK(twice(s, replace("Echo"), replace("Plain EQ")));
    // Its parameters have the values they have now, and it is gone by then.
    const std::string onEq = "{'kind':'parameter.set'," + second + "'parameter':7,'to_value':" + std::to_string(s.cubase.device(vox, 1)->value) + "}";
    CHECK(twice(s, kindStep("insert.remove", "'plugin':'" + host::pluginId(eq) + "'"), onEq));
    const auto bypass = [&](const char* to) { return kindStep("insert.bypass", second + "'bypass':" + to); };
    CHECK(twice(s, bypass("true"), bypass("false")));
    const auto move = [&](const std::string& plugin, int slot) { return kindStep("insert.move", "'plugin':'" + plugin + "','slot':" + std::to_string(slot)); };
    CHECK(twice(s, move(host::pluginId(eq), 1), move(host::pluginId(eq), 2)));
    // Another move of the track puts it elsewhere.
    const std::string first = host::pluginId(s.cubase.device(vox, 0)->id);
    CHECK(s.refused(pair(move(host::pluginId(eq), 1), move(first, 1))).starts_with("after_move: "));
}

void midiOutput()
{
    ChainWorld s;
    s.cubase.addTrack(C::kMidi, "Keys");
    const auto channel = [&](int n) { return kindStep("midi_out.set", "'track':'" + s.track("Keys") + "','channel':" + std::to_string(n)); };
    CHECK(twice(s, channel(5), channel(1)));
}

// A curve that an earlier step writes moves the value, whatever it is now.
void underANewCurve()
{
    ChainWorld s;
    const uint64_t vox = s.cubase.addTrack(C::kAudio, "Vox");
    s.cubase.addTrack(C::kFx, "Hall");
    const uint64_t lead = s.instrument("Lead", "Vital", ChainWorld::vital("Mine", 33), "Mine");
    const std::string of = "'track':'" + s.track("Vox") + "',";
    const auto curve = [&](const std::string& what) { return kindStep("automation.write", what + ",'points':[[3,1,-6],[5,1,-9]]"); };
    const std::string volume = kindStep("mix.set", of + "'volume':'0'");
    CHECK(s.refused(pair(curve(of + "'value':'volume'"), volume)).starts_with("twice: An earlier step of this task writes the automation"));
    s.run("[" + kindStep("send.set", of + "'send':1,'to':'Hall','level':'-12'") + "]");
    s.w.finish();
    CHECK(twice(s, curve(of + "'value':'send','send':1"), kindStep("send.set", of + "'send':1,'level':'-12'")));
    const std::string parameter = "'plugin':'" + host::pluginsOf(lead).instrument->id + "','parameter':7";
    s.run("[{'kind':'parameter.set'," + parameter + ",'to':'60'}]");
    s.w.finish();
    CHECK(twice(s, kindStep("automation.write", parameter + ",'points':[[3,1,0.2],[5,1,0.9]]"), "{'kind':'parameter.set'," + parameter + ",'to':'60'}"));

    s.run("[" + curve(of + "'value':'volume'") + "]");
    s.w.finish();
    s.cubase.readOn.clear();
    const std::string copy = kindStep("automation.copy", of + "'value':'volume','from':[3,1],'to':[5,1],'at':[9,1]");
    s.cubase.channel(vox).volume = 0;
    CHECK(twice(s, copy, volume));
}

} // namespace

void passedAfterTests()
{
    mixerAndRoutes();
    channelsThatMoveAlong();
    songAndTracks();
    parts();
    plugins();
    midiOutput();
    underANewCurve();
}
