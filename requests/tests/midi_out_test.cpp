#include "chain_world.h"
#include "cunductor/requests.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;

std::string set(const std::string& track, const std::string& more) { return kindStep("midi_out.set", "'track':'" + track + "'," + more); }

struct Keys : ChainWorld {
    uint64_t keys, bass;
    std::string id;
    Keys() : keys(cubase.addTrack(C::kMidi, "Keys")), bass(cubase.addTrack(C::kInstrument, "Bass")), id(track("Keys")) { cubase.channel(keys).midiPort = 1; }
    std::pair<uint32_t, int> plays() { return { cubase.channel(keys).midiPort, cubase.channel(keys).midiChannel }; }
};

void setsAndPutsBack()
{
    Keys s;
    s.run("[" + set(s.id, "'to':'02. serum 2 - event input','channel':2") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.plays() == std::make_pair(50u, 2) && s.cubase.rows.empty());
    CHECK(s.w.shown.steps[0].summary == "Keyboard DAW, channel 1 to 02. Serum 2 - Event Input, channel 2");
    CHECK(s.step(0)["now"].str() == "02. Serum 2 - Event Input, channel 2");
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.plays() == std::make_pair(1u, 1));

    s.run("[" + set(s.id, "'to':'none'") + "]");            // Cubase's own "Not Connected" has no name
    CHECK(s.plays() == std::make_pair(0u, 1) && s.step(0)["now"].str() == "none, channel 1");
    s.putBack();
    CHECK(s.plays() == std::make_pair(1u, 1));

    s.run("[" + set(s.id, "'channel':'any'") + "]");       // what is not set stays his
    CHECK(s.plays() == std::make_pair(1u, 0));
    s.cubase.channel(s.keys).midiPort = 48;
    s.putBack();
    CHECK(s.stepState(0) == "put_back" && s.plays() == std::make_pair(48u, 1));

    Keys his;
    his.run("[" + set(his.id, "'channel':5") + "]");
    his.cubase.channel(his.keys).midiChannel = 7;
    his.putBack();
    CHECK(his.stepState(0) == "changed_since" && his.plays().second == 7);

    Keys made;                                              // a track of the task itself
    made.run("[{'kind':'track.create','type':'midi','name':'Arp','as':'$a'}," + set("$a", "'to':'01. Current - MIDI Input','channel':3") + "]");
    CHECK(made.w.windowState() == TaskState::Done && made.cubase.channel(made.cubase.track("Arp")->handle).midiPort == 48 &&
          made.cubase.channel(made.cubase.track("Arp")->handle).midiChannel == 3);
    made.putBack();
    CHECK(made.w.windowState() == TaskState::PutBack && !made.cubase.track("Arp"));
}

void refusals()
{
    Keys s;
    TaskDraft draft;
    const MadeStep no = makeStep(Json::object().set("kind", "midi_out.set").set("track", s.id).set("to", "Serum"), draft);
    CHECK(!no.step && no.reason == "no_such_midi_output" && no.choices.dump() == "[\"none\",\"Keyboard DAW\",\"01. Current - MIDI Input\",\"02. Serum 2 - Event Input\"]");
    CHECK(s.refused("[" + set(s.track("Bass"), "'channel':2") + "]").starts_with("no_midi_output: "));
    CHECK(s.refused("[" + set("$a", "'channel':2") + "]").starts_with("unknown_name"));
    CHECK(s.refused("[" + set(s.id, "'to':'Keyboard DAW','channel':1") + "]") == "no_change: The track plays there already: Keyboard DAW, channel 1.");
    CHECK(s.refused("[" + set(s.id, "'channel':17") + "]").starts_with("bad_step: ") && s.refused("[" + set(s.id, "'channel':0") + "]").starts_with("bad_step: "));
    CHECK(s.refused("[" + set(s.id, "'to':'none'") + "," + set(s.id, "'channel':2") + "]").starts_with("twice: "));
    s.cubase.midiOutputs.push_back({ 60, "Keyboard DAW" });
    CHECK(s.refused("[" + set(s.id, "'to':'Keyboard DAW','channel':2") + "]").starts_with("no_such_midi_output: More than one"));

    Keys old;
    host::stop();
    old.cubase.noMoves = true;
    CHECK(host::start(host::table()).empty());
    CHECK(old.refused("[" + set(old.id, "'channel':2") + "]").starts_with("unavailable: "));
}

// cunductor_project says where a MIDI track plays; an instrument track has no such thing.
void isRead()
{
    Keys s;
    Request r;
    r.op = "project";
    r.args = Json::object();
    const Work work = answer(r);
    std::optional<Reply> reply;
    for (int i = 0; i < 100 && !reply; ++i) {
        reply = work();
        s.cubase.turn();
    }
    CHECK(reply && reply->ok);
    if (!reply) return;
    const std::vector<Json>& tracks = reply->result["tracks"].items();
    CHECK(tracks.size() == 2 && tracks[0]["midi_out"].dump() == "{\"to\":\"Keyboard DAW\",\"channel\":1}" && tracks[1]["midi_out"].isNull());
}

} // namespace

void midiOutTests()
{
    setsAndPutsBack();
    refusals();
    isRead();
}
