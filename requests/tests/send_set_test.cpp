#include <algorithm>

#include "chain_world.h"
#include "cunductor/requests.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;

struct Sends : ChainWorld {
    uint64_t vox = cubase.addTrack(C::kAudio, "Vox"), hall = cubase.addTrack(C::kFx, "Hall"), delay = cubase.addTrack(C::kFx, "Delay");
    std::string send(const std::string& rest) { return kindStep("send.set", "'track':'" + track("Vox") + "'," + rest); }
    host::Send& at(int i) { return cubase.channel(vox).sends[(size_t)i]; }
};

void newSend()
{
    Sends s;
    s.at(0) = { true, false, -3, 6.02, "", { host::Destination::Kind::Fx, "Hall", s.hall, 0 } };
    s.run("[" + s.send("'to':'" + s.track("Delay") + "','level':'-12 dB','pre':true") + "," + s.send("'to':'Hall','level':'-9'") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.at(1).to.name == "Delay" && s.at(1).level == -12 && s.at(1).on && s.at(1).pre && s.at(0).level == -9 && s.at(0).on && !s.cubase.mixed);
    CHECK(s.w.shown.steps[0].title == "Send 2 on Vox" && s.w.shown.steps[0].summary == "empty to Delay, -12.00 dB, before the fader" && s.w.shown.steps[1].summary == "Hall, -3.00 dB to Hall, -9.00 dB");
    CHECK(s.step(0)["now"].str() == "Delay, -12.00 dB, before the fader" && s.w.totals().find("2 sends changed") != std::string::npos);
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.at(1).to.kind == host::Destination::Kind::None && !s.at(1).on && !s.at(1).pre && s.at(1).level == -255 && s.at(0).level == -3);
}

// Live, an FX track's bus came with the kind of an output: the channel is what counts.
void kindOfItsOwn()
{
    Sends s;
    s.cubase.busKind[s.hall] = host::Destination::Kind::Output;
    s.run("[{'kind':'track.create','type':'instrument','name':'New','as':'$n'}," + kindStep("send.set", "'track':'$n','to':'" + s.track("Hall") + "'") + "," + s.send("'to':'" + s.track("Hall") + "'") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.at(0).to.name == "Hall" && s.cubase.channel(s.cubase.track("New")->handle).sends[0].to.name == "Hall");
}

void changes()
{
    Sends s;
    s.at(4) = { true, false, -3, 6.02, "", { host::Destination::Kind::Fx, "Hall", s.hall, 0 } };
    s.run("[" + s.send("'send':5,'on':false") + "]");
    CHECK(!s.at(4).on && s.w.shown.steps[0].summary == "Hall, -3.00 dB to Hall, -3.00 dB, off");
    s.at(4).level = -20;                                    // his: not what the step has set
    s.putBack();
    CHECK(s.at(4).on && s.at(4).level == -20 && s.w.windowState() == TaskState::PutBack);

    s.run("[" + s.send("'send':5,'to':'none'") + "]");
    CHECK(s.at(4).to.kind == host::Destination::Kind::None && s.w.shown.steps[0].summary == "Hall, -20.00 dB to empty");
    s.putBack();
    CHECK(s.at(4).to.name == "Hall" && s.at(4).on && s.at(4).level == -20);

    s.run("[" + s.send("'send':5,'level':'-6 dB'") + "]");
    s.at(4).level = 0;
    s.putBack();
    CHECK(s.at(4).level == 0 && s.stepState(0) == "changed_since");

    // He took off a send that a step had set: the slot keeps its level, and there is nothing left to put back.
    s.run("[" + s.send("'send':2,'to':'Delay','level':'-12 dB'") + "]");
    s.at(1).to = {};
    s.at(1).on = false;
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.stepState(0) != "changed_since" && s.at(1).level == -12);
}

void refusals()
{
    Sends s;
    s.cubase.addTrack(C::kMidi, "Keys");
    s.cubase.addTrack(C::kAudio, "Twin");
    CHECK(s.refused("[" + s.send("'to':'Nowhere'") + "]").starts_with("no_such_destination: ") && s.propose("[" + s.send("'to':'Nowhere'") + "]")["reason"].str() == "no_such_destination");
    CHECK(s.refused("[" + s.send("'to':'" + s.track("Twin") + "'") + "]").starts_with("no_such_destination: "));
    CHECK(s.refused("[" + s.send("'level':'-6'") + "]").starts_with("bad_step: Say which send") && s.refused("[" + s.send("'send':9,'on':true") + "]") == "no_such_send: The track has the sends 1 to 8.");
    CHECK(s.refused("[" + s.send("'send':1,'on':true") + "]").starts_with("empty_send: ") && s.refused("[" + s.send("'to':'Hall','level':'+7 dB'") + "]") == "out_of_range: A send goes up to +6.02 dB.");
    CHECK(s.refused("[" + s.send("'to':'Hall','level':'loud'") + "]").starts_with("bad_value: ") && s.refused("[" + kindStep("send.set", "'track':'" + s.track("Keys") + "','to':'Hall'") + "]").starts_with("no_sends: "));
    CHECK(s.refused("[" + s.send("'to':'Hall'") + "," + s.send("'send':1,'level':'-6'") + "]").starts_with("twice: "));
    s.cubase.addTrack(C::kFx, "Hall");
    CHECK(s.refused("[" + s.send("'to':'Hall'") + "]").starts_with("ambiguous: "));
    s.at(0) = { true, false, -3, 6.02, "", { host::Destination::Kind::Fx, "Delay", s.delay, 0 } };
    CHECK(s.refused("[" + s.send("'to':'Delay','level':'-3.00 dB'") + "]").starts_with("no_change: "));
}

// Where a signal can go is read without a step, and a refusal names the side-chain inputs too.
void destinations()
{
    Sends s;
    for (int i = 0; i < 45; ++i) s.cubase.addTrack(C::kFx, "Fx " + std::to_string(i));
    s.cubase.sideChains = { "Bass: Ins. 1 - Comp" };
    const uint64_t keys = s.cubase.addTrack(C::kMidi, "Keys");
    const auto find = [&](const std::string& args) {
        Request r;
        r.op = "find";
        std::string text = "{'what':'destinations'," + args + "}";
        std::replace(text.begin(), text.end(), '\'', '"');
        r.args = Json::parse(text).value_or(Json());
        const Work work = answer(r);
        const auto reply = work();
        return !reply ? Json() : reply->ok ? reply->result : Json::object().set("code", reply->code);
    };
    TaskDraft draft;
    const Json choices = makeStep(Json::object().set("kind", "send.set").set("track", s.track("Vox")).set("to", "Nowhere"), draft).choices;
    CHECK(choices.items().size() == 49 && choices.items().back().str() == "Bass: Ins. 1 - Comp");
    const std::string vox = "'track':'" + s.track("Vox") + "'";
    const Json all = find(vox);
    CHECK(all["total"].intOr(0) == 49 && all["destinations"].items().size() == 49 && all["destinations"].items().back()["kind"].str() == "side_chain" && all["next"].isNull());
    const Json some = find(vox + ",'words':'fx 1','max':2");
    CHECK(some["total"].intOr(0) == 11 && some["destinations"].items().size() == 2 && some["destinations"].items()[0]["name"].str() == "Fx 1" && some["next"].intOr(0) == 3);
    CHECK(find(vox + ",'of':'output','words':'stereo'")["destinations"].dump() == "[{\"name\":\"Stereo Out\",\"kind\":\"output\"}]");
    CHECK(find("'track':'" + host::trackId(keys) + "'")["cannot_read"].str() == "wrong_kind" && find(vox + ",'of':'x'")["code"].str() == code::badRequest);
}

} // namespace

void sendSetTests()
{
    newSend();
    kindOfItsOwn();
    changes();
    refusals();
    destinations();
}
