// side_chain.set, and what a plug-in that is taken out loses there and gets again.
#include "../src/list.h"
#include "chain_world.h"
#include "cunductor/side_chain.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;
using Kind = host::Destination::Kind;

// A kick, a snare, and a bass with a compressor that can be keyed.
struct DuckWorld : ChainWorld {
    uint64_t kick, snare, bass, drums;

    DuckWorld()
    {
        cubase.installed.push_back({ "ID Comp", "Compressor", "Steinberg", "Fx|Dynamics", false });
        cubase.installed.back().sideChain = true;
        kick = cubase.addTrack(C::kAudio, "Kick");
        snare = cubase.addTrack(C::kAudio, "Snare");
        bass = cubase.addTrack(C::kAudio, "Bass");
        drums = cubase.addTrack(C::kGroup, "Drums");
        cubase.addInsert(bass, 0, "Compressor");
    }
    C::Device& comp() { return *cubase.device(bass, 0); }
    host::Send& send(uint64_t track, int i) { return cubase.channel(track).sends[(size_t)i]; }
    bool goesIn(uint64_t track, int i) { return send(track, i).to.kind == Kind::SideChain && send(track, i).to.bus == comp().sideBus; }
    host::Destination group() { return { Kind::Group, "Drums", cubase.channelOf(drums), 0 }; }
    std::string set(const std::string& rest) { return kindStep("side_chain.set", "'plugin':'" + pluginIdOf(bass, 0) + "'," + rest); }
    std::string from(std::initializer_list<const char*> names)
    {
        std::string all;
        for (const char* n : names) all += (all.empty() ? "'" : ",'") + track(n) + "'";
        return "'from':[" + all + "]";
    }
};

void ducks()
{
    DuckWorld s;
    s.send(s.kick, 0).to = s.group();
    s.run("[" + s.set(s.from({ "Kick" })) + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.comp().sideOn && s.goesIn(s.kick, 1) && s.send(s.kick, 1).on && s.send(s.kick, 1).level == 0 && !s.goesIn(s.kick, 0) && !s.cubase.mixed);
    CHECK(s.w.shown.steps[0].title == "Side-Chain, Compressor (insert 1) on Bass" && s.w.shown.steps[0].summary == "Off to Kick, 0.00 dB");
    CHECK(s.step(0)["sends"].items()[0]["send"].intOr(0) == 2 && s.step(0)["now"].str() == "Kick, 0.00 dB");
    CHECK(s.refused("[" + s.set(s.from({ "Kick" })) + "]").starts_with("no_change: "));
    s.settle();
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && !s.comp().sideOn && s.send(s.kick, 1).to.kind == Kind::None && !s.cubase.mixed);

    // Another one, before the fader, quieter; then the first is out, and off is all of it.
    s.settle();
    s.run("[" + s.set(s.from({ "Kick", "Snare" }) + ",'level':'-6 dB','pre':true") + "]");
    CHECK(s.goesIn(s.kick, 1) && s.goesIn(s.snare, 0) && s.send(s.snare, 0).level == -6 && s.send(s.snare, 0).pre);
    CHECK(s.step(0)["now"].str() == "Kick and Snare, -6.00 dB");
    s.settle();
    s.run("[" + s.set(s.from({ "Snare" })) + "]");
    CHECK(s.w.windowState() == TaskState::Done && !s.goesIn(s.kick, 1) && s.goesIn(s.snare, 0) && s.send(s.snare, 0).level == -6 && s.comp().sideOn);
    s.settle();
    s.run("[" + s.set("'on':false") + "]");
    CHECK(s.w.windowState() == TaskState::Done && !s.goesIn(s.snare, 0) && !s.comp().sideOn && !s.cubase.mixed && s.step(0)["now"].str() == "Off");
    s.settle();
    s.putBack();
    CHECK(s.comp().sideOn && s.goesIn(s.snare, 0) && s.send(s.snare, 0).on && s.send(s.snare, 0).level == -6 && !s.goesIn(s.kick, 1) && !s.cubase.mixed);
}

void refusals()
{
    DuckWorld s;
    s.cubase.addInsert(s.bass, 1, "Echo");
    CHECK(s.refused("[" + kindStep("side_chain.set", "'plugin':'" + s.pluginIdOf(s.bass, 1) + "'," + s.from({ "Kick" })) + "]").starts_with("no_side_chain: "));
    CHECK(s.refused("[" + s.set(s.from({ "Bass" })) + "]").starts_with("own_track: ") && s.refused("[" + s.set(s.from({ "Kick", "Kick" })) + "]").starts_with("bad_step: "));
    CHECK(s.refused("[" + s.set("'from':[]") + "]").starts_with("bad_step: ") && s.refused("[" + s.set(s.from({ "Kick" }) + ",'on':false") + "]").starts_with("bad_step: "));
    CHECK(s.refused("[" + s.set(s.from({ "Kick" }) + ",'level':'loud'") + "]").starts_with("bad_value: ") && s.refused("[" + s.set(s.from({ "Kick" }) + ",'level':'12 dB'") + "]").starts_with("out_of_range: "));
    CHECK(s.refused("[" + s.set("'on':false") + "]").starts_with("no_change: "));
    CHECK(s.refused("[" + s.set(s.from({ "Kick" })) + "," + s.set(s.from({ "Snare" })) + "]").starts_with("twice: "));
    for (host::Send& send : s.cubase.channel(s.kick).sends) send.to = s.group();
    CHECK(s.refused("[" + s.set(s.from({ "Kick" })) + "]").starts_with("no_such_send: "));
}

// Something is not as the client read it when it begins.
void movedBefore()
{
    DuckWorld s;
    CHECK(s.propose("[" + s.set(s.from({ "Kick" })) + "]")["state"].str() == "running");
    s.send(s.kick, 0).to = s.group();
    s.w.click();
    CHECK(s.w.windowState() == TaskState::Refused && !s.comp().sideOn && s.send(s.kick, 0).to.kind == Kind::Group);
}

// He has turned the send since: it stays until he agrees.
void movedSince()
{
    DuckWorld s;
    s.run("[" + s.set(s.from({ "Kick" })) + "]");
    s.settle();
    s.send(s.kick, 0).level = -9;
    s.putBack();
    CHECK(s.stepState(0) == "changed_since" && s.comp().sideOn && s.goesIn(s.kick, 0) && s.step(0)["now"].str() == "Kick, -9.00 dB");
    s.w.desk->goBack(kStudio, "r1", { true, {} });
    for (int i = 0; i < 100 && !(*s.w.desk->backResult("r1"))["over"].boolOr(false); ++i) s.w.run(), s.later();
    CHECK(!s.comp().sideOn && s.send(s.kick, 0).to.kind == Kind::None);
}

// The plug-in goes and comes back: with its switch, and with what goes into it.
void comesBackWithIt()
{
    for (const bool on : { true, false }) {
        DuckWorld s;
        s.run("[" + s.set(s.from({ "Kick" }) + ",'level':'-6 dB','pre':true") + "]");
        s.settle();
        s.comp().sideOn = on;
        s.w.goesOn = false;
        const int bus = s.comp().sideBus;
        s.comp().automated = true;
        s.cubase.track(s.bass)->curves.push_back({ 6, s.comp().id, 0, 7, { { 0, 0.25 }, { 8, 0.75 } } });
        s.run("[" + kindStep("insert.remove", "'plugin':'" + s.pluginIdOf(s.bass, 0) + "'") + "]");
        CHECK(!s.cubase.device(s.bass, 0) && s.send(s.kick, 0).to.kind == Kind::None && s.step(0)["note"].str().find("Its side-chain goes with it. Put back sets it again") != std::string::npos);
        s.settle();
        s.putBack();
        CHECK(s.w.windowState() == TaskState::PutBack && s.cubase.device(s.bass, 0) && !s.cubase.mixed);
        if (!s.cubase.device(s.bass, 0)) return;
        CHECK(s.comp().sideBus != bus && s.comp().sideOn == on && s.goesIn(s.kick, 0) && s.send(s.kick, 0).on && s.send(s.kick, 0).level == -6 && s.send(s.kick, 0).pre);
        CHECK(s.step(0)["why"].isNull() && s.cubase.track(s.bass)->curves.size() == 1 && s.cubase.track(s.bass)->curves[0].device == s.comp().id);
    }
    // The send has another use by then.
    DuckWorld s;
    s.run("[" + s.set(s.from({ "Kick", "Snare" })) + "]");
    s.settle();
    s.run("[" + kindStep("insert.remove", "'plugin':'" + s.pluginIdOf(s.bass, 0) + "'") + "]");
    s.settle();
    s.send(s.kick, 0).to = s.group();
    s.putBack();
    CHECK(s.cubase.device(s.bass, 0) && s.send(s.kick, 0).to.kind == Kind::Group && s.goesIn(s.snare, 0) && s.comp().sideOn);
    CHECK(s.step(0)["why"].str().find("what is sent into its side-chain") != std::string::npos);
}

void reads()
{
    DuckWorld s;
    s.run("[" + s.set(s.from({ "Kick" }) + ",'level':'-6 dB'") + "]");
    Request r;
    r.args.set("track", s.track("Bass"));
    const Json sides = channel(r)()->result["side_chains"];
    CHECK(sides.items().size() == 1 && sides.items()[0]["on"].boolOr(false) && sides.items()[0]["from"].items()[0]["name"].str() == "Kick" && sides.items()[0]["from"].items()[0]["send"].intOr(0) == 1);
}

} // namespace

void sideChainTests()
{
    ducks();
    refusals();
    movedBefore();
    movedSince();
    comesBackWithIt();
    reads();
}
