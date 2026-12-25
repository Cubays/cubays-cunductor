#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

std::string mix(const std::string& track, const std::string& what) { return "[{'kind':'mix.set','track':'" + track + "'," + what + "}]"; }

void values()
{
    SongWorld s;
    const uint64_t vox = s.cubase.addTrack(host::FakeCubase::kAudio, "Vox"), keys = s.cubase.addTrack(host::FakeCubase::kMidi, "Keys");
    s.cubase.channel(keys).volume = 100;
    s.run("[{'kind':'mix.set','track':'" + s.track("Vox") + "','volume':'-8 dB'},{'kind':'mix.set','track':'" + s.track("Vox") + "','pan':'L20'},"
          "{'kind':'mix.set','track':'" + s.track("Vox") + "','mute':true},{'kind':'mix.set','track':'" + s.track("Keys") + "','volume':'90'}]");
    CHECK(s.cubase.channel(vox).volume == -8 && s.cubase.channel(vox).pan == -20 && s.cubase.channel(vox).mute && s.cubase.channel(keys).volume == 90);
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.rows.empty());
    const World::Steps& t = s.w.shown;
    CHECK(t.steps[0].title == "Volume on Vox" && t.steps[0].effect == Effect::Change && t.steps[0].summary == "0.00 dB to -8.00 dB");
    CHECK(t.steps[1].summary == "C to L20" && t.steps[2].summary == "Off to On" && t.steps[3].summary == "100 to 90");
    CHECK(t.steps[2].rows[0].kind == DetailRow::Kind::Text && t.steps[1].rows[0].kind == DetailRow::Kind::Dial && !t.steps[1].opens);
    CHECK(s.w.totals() == "2 volumes changed, 1 pan changed, 1 mute changed");
    CHECK(s.step(0)["now"].str() == "-8.00 dB");
    s.cubase.channel(vox).volume = 0;       // his undo in the MixConsole: what was read after the write is not "now" any more
    s.later();
    CHECK(s.stepState(0) == "put_back" && !s.step(0).has("now") && s.step(1)["now"].str() == "L20");
    s.cubase.channel(vox).volume = -8;      // and his redo
    s.later();
    CHECK(s.stepState(0) == "done" && s.step(0)["now"].str() == "-8.00 dB");

    s.cubase.channel(vox).pan = 30;         // his
    s.putBack();
    CHECK(s.cubase.channel(vox).volume == 0 && s.cubase.channel(vox).pan == 30 && !s.cubase.channel(vox).mute && s.cubase.channel(keys).volume == 100);
    CHECK(s.w.windowState() == TaskState::PutBackPart && s.stepState(1) == "changed_since" && s.stepState(0) == "put_back");
}

// Several values of one channel in one step: each is checked, read back and named by itself.
void several()
{
    SongWorld s;
    const uint64_t vox = s.cubase.addTrack(host::FakeCubase::kAudio, "Vox");
    const auto is = [&](double volume, double pan, bool mute, bool solo) {
        const auto& c = s.cubase.channel(vox);
        return c.volume == volume && c.pan == pan && c.mute == mute && c.solo == solo;
    };
    s.run(mix(s.track("Vox"), "'volume':'-8 dB','pan':'L20','mute':true,'solo':true"));
    CHECK(is(-8, -20, true, true) && s.w.windowState() == TaskState::Done && s.result()["steps"].items().size() == 4);
    const char *const target[] = { "Volume", "Pan", "Mute", "Solo" }, *const now[] = { "-8.00 dB", "L20", "On", "On" };
    for (size_t i = 0; i < 4; ++i)
        CHECK(s.step(i)["step"].intOr(0) == 1 && s.step(i)["target"].dump() == "[\"Vox\",\"" + std::string(target[i]) + "\"]" && s.step(i)["now"].str() == now[i] && s.stepState(i) == "done");
    s.putBack();
    CHECK(is(0, 0, false, false) && s.w.windowState() == TaskState::PutBack);

    // One that is so already is named and the others are set; the last word is with the later step.
    s.run(mix(s.track("Vox"), "'volume':'0','pan':'R10'"));
    CHECK(is(0, 10, false, false) && s.result()["steps"].items().size() == 1 && s.step(0)["already_so"].dump() == "[\"The volume of that track is 0.00 dB already.\"]");
    CHECK(s.refused(mix(s.track("Vox"), "'volume':'0','pan':'R10'")) == "no_change: The volume of that track is 0.00 dB already. The pan of that track is R10 already.");
    s.run("[{'kind':'mix.set','track':'" + s.track("Vox") + "','volume':'0','pan':'C'},{'kind':'mix.set','track':'" + s.track("Vox") + "','volume':'-3'}]");
    CHECK(is(-3, 0, false, false) && s.step(1)["step"].intOr(0) == 2);

    // Any one that cannot be: nothing of it.
    CHECK(s.refused(mix(s.track("Vox"), "'volume':'-8','pan':'L200'")).starts_with("out_of_range: The value goes from L100 to R100.") && is(-3, 0, false, false));
    CHECK(s.refused("[{'kind':'mix.set','track':'" + s.track("Vox") + "','volume':'-8','pan':'L5'},{'kind':'mix.set','track':'" + s.track("Vox") + "','pan':'L6'}]").starts_with("twice"));

    // A new track, and what its instrument has to be there for.
    s.run("[{'kind':'track.create','type':'audio','name':'Bass','as':'$b'},{'kind':'mix.set','track':'$b','volume':'-6','pan':'R5'}]");
    CHECK(s.cubase.channel(s.cubase.track("Bass")->handle).volume == -6 && s.cubase.channel(s.cubase.track("Bass")->handle).pan == 5 && s.w.windowState() == TaskState::Done);
}

void solo()
{
    SongWorld s;
    const uint64_t vox = s.cubase.addTrack(host::FakeCubase::kAudio, "Vox");
    s.run(mix(s.track("Vox"), "'solo':true"));
    CHECK(s.cubase.channel(vox).solo && s.w.windowState() == TaskState::Done && s.w.shown.steps[0].title == "Solo on Vox" && s.w.shown.steps[0].summary == "Off to On" && s.step(0)["now"].str() == "On");
    CHECK(s.refused(mix(s.track("Vox"), "'solo':true")).starts_with("no_change: ") && s.refused(mix(s.track("Vox"), "'solo':1")).starts_with("bad_"));
    s.run(mix(s.track("Vox"), "'solo':false"));         // while something is soloed: a mute would not stay, this does
    CHECK(!s.cubase.channel(vox).solo);
    s.putBack();
    CHECK(s.cubase.channel(vox).solo && s.w.windowState() == TaskState::PutBack);
}

// A Link Group: each step changes the track it names and no other, so that every one of them can have its own value.
void linkedTracks()
{
    using C = host::FakeCubase;
    SongWorld s;
    const uint64_t a = s.cubase.addTrack(C::kAudio, "Vox 1"), b = s.cubase.addTrack(C::kAudio, "Vox 2"), c = s.cubase.addTrack(C::kAudio, "Vox 3");
    s.cubase.channel(b).volume = -3;
    s.cubase.links.push_back({ 1, { a, b, c } });
    const std::string first = "{'kind':'mix.set','track':'" + s.track("Vox 1") + "','volume':'-6'}", second = "{'kind':'mix.set','track':'" + s.track("Vox 2") + "','volume':'-9'}";
    s.run("[" + first + "," + second + "]");
    CHECK(s.cubase.channel(a).volume == -6 && s.cubase.channel(b).volume == -9 && s.cubase.channel(c).volume == 0 && s.w.windowState() == TaskState::Done);
    const Change& t = s.w.shown.steps[0];
    CHECK(t.summary == "0.00 dB to -6.00 dB" && t.rows.size() == 1 && t.warning.empty() && t.note.empty() && s.w.totals() == "2 volumes changed");
    CHECK(s.step(0)["linked"].dump() == "[{\"name\":\"Vox 2\",\"id\":\"" + s.track("Vox 2") + "\"},{\"name\":\"Vox 3\",\"id\":\"" + s.track("Vox 3") + "\"}]" && !s.step(0).has("moves_along"));
    s.cubase.channel(b).volume = -20;       // his: only that one stays
    s.putBack();
    CHECK(s.cubase.channel(a).volume == 0 && s.cubase.channel(b).volume == -20 && s.cubase.channel(c).volume == 0);
    CHECK(s.w.windowState() == TaskState::PutBackPart && s.stepState(0) == "put_back" && s.stepState(1) == "changed_since");
    CHECK(s.refused("[" + first + "," + first + "]").starts_with("twice: An earlier step of this task sets the volume of this track already"));

    // Linked, or Q-Link switched on, between the window and the click: still nobody but the one that is named.
    s.cubase.links.clear();
    s.propose("[" + first + "]");
    CHECK(!s.result()["steps"].items()[0].has("linked"));
    s.cubase.links.push_back({ 7, { a, b, c } });
    s.w.click();
    CHECK(s.cubase.channel(a).volume == -6 && s.cubase.channel(b).volume == -20 && s.cubase.channel(c).volume == 0 && s.w.windowState() == TaskState::Done);
    s.putBack();
    CHECK(s.cubase.channel(a).volume == 0 && s.cubase.channel(b).volume == -20 && s.cubase.channel(c).volume == 0 && s.w.windowState() == TaskState::PutBack);

    // Many of them: named up to a dozen, and counted.
    for (int i = 0; i < 20; ++i) s.cubase.links[0].tracks.push_back(s.cubase.addTrack(C::kAudio, "More"));
    s.propose(mix(s.track("Vox 1"), "'pan':'L20'"));
    CHECK(s.step(0)["linked"].items().size() == 12 && s.step(0)["linked_total"].intOr(0) == 22);
    CHECK(s.step(0)["linked"].items()[2]["name"].str() == "More (1st of 20, row 4)");

    // An output has a track in Cubase that he does not see.
    SongWorld o;
    const uint64_t vox = o.cubase.addTrack(C::kAudio, "Vox"), io = o.cubase.addTrack(C::kFolder, "Input/Output"), out = o.cubase.addTrack(C::kGroup, "Stereo Out 2");
    o.cubase.track(io)->system = o.cubase.track(io)->hidden = o.cubase.track(out)->system = true;
    o.cubase.track(out)->folder = io;
    o.cubase.links.push_back({ 1, { vox, out } });
    o.cubase.turn();
    o.propose(mix(o.track("Vox"), "'volume':'-6'"));
    CHECK(o.step(0)["linked"].dump() == "[{\"name\":\"Stereo Out 2\",\"id\":\"" + o.track("Stereo Out 2") + "\"}]");
}

// The mute of a group goes on to what is routed into it, whether anyone wants that or not.
void groupMute()
{
    using C = host::FakeCubase;
    SongWorld s;
    const uint64_t a = s.cubase.addTrack(C::kAudio, "Vox 1"), b = s.cubase.addTrack(C::kAudio, "Vox 2"), g = s.cubase.addTrack(C::kGroup, "Voices");
    s.cubase.channel(b).mute = true;
    const std::string mute = "{'kind':'mix.set','track':'" + s.track("Voices") + "','mute':true}";
    s.cubase.links.push_back({ 4, {}, g });         // nothing routed into it yet: it is alone, though Cubase says it leads
    s.run("[" + mute + "]");
    CHECK(s.cubase.channel(g).mute && s.w.windowState() == TaskState::Done && !s.step(0).has("moves_along"));
    s.putBack();
    CHECK(!s.cubase.channel(g).mute && s.w.windowState() == TaskState::PutBack);

    s.cubase.links[0].tracks = { a, b };
    CHECK(s.refused("[" + mute + ",{'kind':'mix.set','track':'" + s.track("Vox 1") + "','mute':true}]").starts_with("twice: ") && s.refusal["step"].intOr(0) == 2);
    CHECK(s.refused("[{'kind':'mix.set','track':'" + s.track("Vox 1") + "','mute':true}," + mute + "]") ==
          "twice: An earlier step of this task sets the mute of \"Vox 1\", which this one moves along. Set one of the two.");
    s.run("[" + mute + ",{'kind':'mix.set','track':'" + s.track("Voices") + "','volume':'-3'}]");
    const Change& t = s.w.shown.steps[0];
    CHECK(t.summary == "Off to On, 2 more along" && t.rows.size() == 3 && t.rows[1].label == "Vox 1" && t.rows[1].oldValue->text == "Off" && t.rows[1].newValue->text == "moves along");
    CHECK(s.step(0)["moves_along"].dump() == "[\"Vox 1\",\"Vox 2\"]" && !s.step(0).has("linked") && !s.step(1).has("moves_along") && s.cubase.channel(a).mute);
    s.putBack();
    CHECK(!s.cubase.channel(g).mute && !s.cubase.channel(a).mute && s.cubase.channel(b).mute && s.w.windowState() == TaskState::PutBack);

    s.cubase.links.clear();
    s.propose("[" + mute + "]");
    s.cubase.links.push_back({ 4, { a, b }, g });   // routed into it since the window came up
    s.w.click();
    CHECK(!s.cubase.channel(g).mute && !s.cubase.channel(a).mute && s.w.stepMessage(0) == "Other channels move along now than the ones shown.");
}

// A VCA fader moves the others a turn later, and cannot be moved without them.
void vca()
{
    SongWorld s;
    const uint64_t a = s.cubase.addTrack(host::FakeCubase::kAudio, "Vox 1"), b = s.cubase.addTrack(host::FakeCubase::kAudio, "Vox 2"), v = s.cubase.addTrack(host::FakeCubase::kVca, "VCA 1");
    s.cubase.channel(b).volume = -3;
    s.cubase.links.push_back({ 1, { a, b }, v });
    s.run(mix(s.track("VCA 1"), "'volume':'-5'"));
    CHECK(s.cubase.channel(v).volume == -5 && s.cubase.channel(a).volume == -5 && s.cubase.channel(b).volume == -8 && s.w.windowState() == TaskState::Done);
    s.cubase.channel(b).volume = -1;        // his
    s.putBack();
    s.cubase.turn();
    CHECK(s.cubase.channel(v).volume == 0 && s.cubase.channel(a).volume == 0 && s.cubase.channel(b).volume == -1 && s.w.windowState() == TaskState::PutBackPart);
    const std::string fader = "{'kind':'mix.set','track':'" + s.track("VCA 1") + "','volume':'-5'}", one = "{'kind':'mix.set','track':'" + s.track("Vox 1") + "','volume':'-2'}";
    CHECK(s.refused("[" + fader + "," + one + "]").starts_with("twice: ") && s.refused("[" + one + "," + fader + "]").starts_with("twice: "));
    s.run("[" + one + "]");                 // a track on a fader goes by itself
    CHECK(s.cubase.channel(a).volume == -2 && s.cubase.channel(v).volume == 0 && s.cubase.channel(b).volume == -1 && s.w.windowState() == TaskState::Done);

    s.run("[" + fader + "]");               // one more hangs on the fader by the time it is put back: it ends where it is now
    const uint64_t late = s.cubase.addTrack(host::FakeCubase::kAudio, "Vox 3");
    s.cubase.links[0].tracks.push_back(late);
    s.cubase.channel(late).volume = -4;
    s.putBack();
    s.cubase.turn();
    CHECK(s.cubase.channel(v).volume == 0 && s.cubase.channel(a).volume == -2 && s.cubase.channel(b).volume == -1 && s.cubase.channel(late).volume == -4 && s.w.windowState() == TaskState::PutBack);
    CHECK(s.refused(mix(s.track("VCA 1"), "'pan':'L20'")) == "not_there: The mixer channel of this track has no pan.");
}

void newTracks()
{
    SongWorld s;
    s.run("[{'kind':'track.create','type':'instrument','name':'Bass','as':'$b'},{'kind':'track.create','type':'midi','name':'Keys','as':'$k'},"
          "{'kind':'mix.set','track':'$b','volume':'-8 dB'},{'kind':'mix.set','track':'$k','volume':'90'}]");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.channel(s.cubase.track("Bass")->handle).volume == -8 && s.cubase.channel(s.cubase.track("Keys")->handle).volume == 90);
    CHECK(s.w.shown.steps[2].title == "Volume on Bass (new)" && s.w.shown.steps[2].summary == "-8.00 dB" && s.w.shown.steps[2].note.empty());
    s.putBack();
    CHECK(s.cubase.tracks.empty() && s.w.windowState() == TaskState::PutBack);
    const std::string made = "[{'kind':'track.create','type':'midi','name':'Keys','as':'$k'},{'kind':'mix.set','track':'$k',";
    CHECK(s.refused(made + "'volume':'-8 dB'}]").starts_with("bad_value: \"volume\" is not a value of this channel. This is a MIDI track"));
    CHECK(s.refused(made + "'volume':'128'}]").starts_with("out_of_range: The value goes from Off to 127.") && s.refused(made + "'pan':'-63'}]") == "taken");
    CHECK(s.refused("[{'kind':'track.create','type':'instrument','name':'Bass','as':'$b'},{'kind':'mix.set','track':'$b','pan':'R10'}]").starts_with("not_there: A new instrument track has no pan"));
    CHECK(s.refused(made + "'mute':true},{'kind':'mix.set','track':'$k','mute':false}]").starts_with("twice"));
}

void refusals()
{
    SongWorld s;
    const uint64_t vox = s.cubase.addTrack(host::FakeCubase::kAudio, "Vox"), keys = s.cubase.addTrack(host::FakeCubase::kAudio, "Keys");
    const std::string id = s.track("Vox");
    CHECK(s.refused("[{'kind':'mix.set','track':'" + id + "'}]").starts_with("bad_step"));
    CHECK(s.refused(mix(id, "'volume':'loud'")) == "bad_value: \"volume\" is not a value of this channel. A volume is \"-8 dB\" or \"-oo\"." && s.refused(mix(id, "'volume':-8")).starts_with("bad_value"));
    CHECK(s.refused(mix(id, "'mute':'yes'")).starts_with("bad_value") && s.refused(mix(id, "'pan':'L200'")).starts_with("out_of_range: The value goes from L100 to R100."));
    CHECK(s.refused(mix(id, "'volume':'40'")).starts_with("out_of_range") && s.refused(mix(id, "'volume':'nan'")).starts_with("out_of_range"));
    CHECK(s.refused(mix(id, "'volume':'0'")) == "no_change: The volume of that track is 0.00 dB already.");
    CHECK(s.refused(mix(id, "'volume':'-oo'")) == "taken");
    s.cubase.channel(vox).twoPans = true;
    CHECK(s.refused(mix(id, "'pan':'C'")).starts_with("other_panner"));
    s.cubase.channel(vox).write = true;
    CHECK(s.refused(mix(id, "'volume':'-3'")).starts_with("automation_write"));
    s.cubase.channel(vox).write = false;
    s.cubase.channel(vox).holds = 0;
    CHECK(s.refused(mix(id, "'volume':'-3'")).starts_with("automation_holds"));
    s.cubase.channel(vox).holds = -1;
    s.propose(mix(id, "'volume':'-3'"));
    CHECK(s.w.shown.steps[0].warning == "Whether automation sets it back cannot be read.");
    s.cubase.channel(vox).volume = -1;      // moved between the window and the click
    s.w.click();
    CHECK(s.cubase.channel(vox).volume == -1 && s.w.windowState() == TaskState::Refused && s.cubase.writes == 0);
    s.cubase.channel(keys).solo = true;
    CHECK(s.refused(mix(id, "'mute':true")).starts_with("solo_active"));
}

// The same with an FX channel, and where the ones that are routed into it are linked with it too.
void otherSources()
{
    using C = host::FakeCubase;
    SongWorld s;
    const uint64_t a = s.cubase.addTrack(C::kAudio, "Vox 1"), fx = s.cubase.addTrack(C::kFx, "Reverb"), g = s.cubase.addTrack(C::kGroup, "Voices");
    s.cubase.links = { { 4, { a }, fx } };
    s.run(mix(s.track("Reverb"), "'mute':true"));
    CHECK(s.w.shown.steps[0].summary == "Off to On, 1 more along" && s.cubase.channel(fx).mute && s.cubase.channel(a).mute && s.w.windowState() == TaskState::Done);
    s.putBack();
    CHECK(!s.cubase.channel(fx).mute && !s.cubase.channel(a).mute && s.w.windowState() == TaskState::PutBack);

    // Only linked with it: they stay, and nothing has to be said about it.
    s.cubase.links = { { 7, { a, g } } };
    s.run(mix(s.track("Voices"), "'mute':true"));
    CHECK(s.w.shown.steps[0].warning.empty() && s.w.shown.steps[0].summary == "Off to On" && s.cubase.channel(g).mute && !s.cubase.channel(a).mute && s.w.windowState() == TaskState::Done);
    s.putBack();
    s.cubase.links = { { 7, { a, g } }, { 4, { a }, g } };
    s.run(mix(s.track("Voices"), "'mute':true"));
    CHECK(s.w.shown.steps[0].warning.empty() && s.w.shown.steps[0].summary == "Off to On, 1 more along" && s.cubase.channel(g).mute && s.cubase.channel(a).mute && s.w.windowState() == TaskState::Done);
    s.putBack();
    CHECK(!s.cubase.channel(g).mute && !s.cubase.channel(a).mute && s.w.windowState() == TaskState::PutBack);
}

} // namespace

void mixSetTests()
{
    values();
    several();
    solo();
    linkedTracks();
    groupMute();
    otherSources();
    vca();
    newTracks();
    refusals();
}
