// channel.copy: one channel is set up like another.
#include <cmath>

#include "chain_world.h"
#include "cunductor/strip.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;
using Kind = host::Destination::Kind;
constexpr int kEq = host::kEqSlot, kPre = host::kPreSlot, kComp = host::kCompressorSlot;

// Two guitars: the first is set up, the second has a few things of its own.
struct GuitarWorld : ChainWorld {
    uint64_t one = cubase.addTrack(C::kAudio, "Gtr 1"), two = cubase.addTrack(C::kAudio, "Gtr 2"), fx = cubase.addTrack(C::kFx, "Reverb");

    GuitarWorld()
    {
        cubase.addInsert(one, 0, "Echo");
        cubase.device(one, 0)->state = "short";
        cubase.addInsert(one, 2, "Plain EQ");
        cubase.device(one, 2)->state = "bright";
        cubase.device(one, 2)->bypassed = true;
        cubase.addModule(one, "Tube Compressor");
        cubase.setPlain(one, kComp, "Drive", 3);
        cubase.setPlain(one, kEq, "EQ 2 On", 1);
        cubase.setPlain(one, kEq, "EQ 2 Freq", 250);
        cubase.setPlain(one, kEq, "EQ 2 Gain", -4);
        cubase.setPlain(one, kPre, "LC-On", 1);
        cubase.setPlain(one, kPre, "LC-Freq", 90);
        host::Send& s = cubase.channel(one).sends[1];
        s.to = { Kind::Fx, "Reverb", cubase.channelOf(fx), 0 };
        s.level = -12, s.on = true;
        cubase.channel(one).volume = -5;
        cubase.channel(one).pan = -30;

        cubase.addInsert(two, 0, "Echo");
        cubase.device(two, 0)->state = "long";
        cubase.addInsert(two, 1, "Echo");
        cubase.addModule(two, "Noise Gate");
        cubase.setPlain(two, kEq, "EQ 3 On", 1);
        cubase.setPlain(two, kEq, "EQ 3 Gain", 6);
        cubase.channel(two).volume = 2;
        cubase.channel(two).sends[2].to = s.to;
    }
    std::string copy(const std::string& to, const std::string& more = "") { return "[" + kindStep("channel.copy", "'from':'" + track("Gtr 1") + "','to':[" + to + "]" + more) + "]"; }
    std::string second() { return "'" + track("Gtr 2") + "'"; }
    double plain(uint64_t t, int slot, const char* param) { return cubase.plain(t, slot, param); }
};

bool likeTheFirst(GuitarWorld& s, uint64_t t)
{
    const auto *a = s.cubase.device(t, 0), *b = s.cubase.device(t, 2);
    const host::Send& send = s.cubase.channel(t).sends[1];
    return a && a->name == "Echo" && a->state == "short" && !s.cubase.device(t, 1) && b && b->name == "Plain EQ" && b->state == "bright" && b->bypassed && !s.cubase.strip(t, host::kGateSlot) &&
           s.cubase.strip(t, kComp) && s.plain(t, kComp, "Drive") == 3 && s.plain(t, kEq, "EQ 2 On") == 1 && std::fabs(s.plain(t, kEq, "EQ 2 Freq") - 250) < 0.1 && s.plain(t, kEq, "EQ 2 Gain") == -4 &&
           s.plain(t, kEq, "EQ 3 On") == 0 && s.plain(t, kPre, "LC-On") == 1 && std::fabs(s.plain(t, kPre, "LC-Freq") - 90) < 0.1 && send.to.channel == s.cubase.channelOf(s.fx) && std::fabs(send.level + 12) < 0.01 && send.on && s.cubase.channel(t).sends[2].to.kind == Kind::None;
}

void copies()
{
    GuitarWorld s;
    s.run(s.copy(s.second()));
    CHECK(s.w.windowState() == TaskState::Done && likeTheFirst(s, s.two) && !s.cubase.mixed);
    CHECK(s.cubase.channel(s.two).volume == 2 && s.cubase.channel(s.two).pan == 0);
    const Json steps = s.result()["steps"];
    CHECK(steps.items().size() == 9 && steps.items()[0]["now"].str() == "Echo, as on Gtr 1" && steps.items()[5]["now"].str() == "Band 2: Parametric II, 250.0Hz, -4.0dB" && steps.items()[8]["now"].str() == "empty");
    for (const Json& step : steps.items()) CHECK(step["step"].intOr(0) == 1);
    s.settle();
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && !s.cubase.mixed && s.cubase.device(s.two, 0) && s.cubase.device(s.two, 0)->state == "long" && s.cubase.device(s.two, 1) && !s.cubase.device(s.two, 2));
    CHECK(s.cubase.strip(s.two, host::kGateSlot) && !s.cubase.strip(s.two, kComp) && s.plain(s.two, kEq, "EQ 2 On") == 0 && s.plain(s.two, kEq, "EQ 3 On") == 1 && s.plain(s.two, kEq, "EQ 3 Gain") == 6);
    CHECK(s.plain(s.two, kPre, "LC-On") == 0 && s.cubase.channel(s.two).sends[1].to.kind == Kind::None && s.cubase.channel(s.two).sends[2].to.kind == Kind::Fx);
}

void onlyParts()
{
    GuitarWorld s;
    s.run(s.copy(s.second(), ",'what':['eq','volume','pan']"));
    CHECK(s.w.windowState() == TaskState::Done && s.plain(s.two, kEq, "EQ 2 Gain") == -4 && s.cubase.device(s.two, 0)->state == "long" && s.cubase.strip(s.two, host::kGateSlot));
    CHECK(std::fabs(s.cubase.channel(s.two).volume + 5) < 0.01 && s.cubase.channel(s.two).pan == -30 && s.cubase.channel(s.two).sends[1].to.kind == Kind::None);
    CHECK(s.refused(s.copy(s.second(), ",'what':['eq','volume','pan']")).starts_with("no_change: "));
    CHECK(s.refused(s.copy(s.second(), ",'what':['colour']")).starts_with("bad_step: ") && s.refused(s.copy("'" + s.track("Gtr 1") + "'")).starts_with("bad_step: ") && s.refused(s.copy("")).starts_with("bad_step: "));
    s.cubase.addTrack(C::kMidi, "Keys");
    CHECK(s.refused(s.copy("'" + s.track("Keys") + "'")).starts_with("no_strip: "));
    // What an earlier step makes of the source is not known yet.
    const std::string eq = kindStep("eq.set", "'track':'" + s.track("Gtr 1") + "','band':1,'gain':'2 dB'");
    CHECK(s.refused("[" + eq + "," + s.copy(s.second()).substr(1)).starts_with("after_change: "));
}

// Onto two at once, one of them made by the same task.
void ontoNew()
{
    GuitarWorld s;
    s.run("[{'kind':'track.create','type':'audio','name':'Gtr 3','as':'$g'}," + s.copy(s.second() + ",'$g'").substr(1));
    const auto* made = s.cubase.track("Gtr 3");
    CHECK(s.w.windowState() == TaskState::Done && made && likeTheFirst(s, s.two) && likeTheFirst(s, made->handle) && !s.cubase.mixed);
    if (s.w.windowState() != TaskState::Done) printf("  %s\n", s.result().dump().c_str());
    s.settle();
    s.putBack();
    CHECK(!s.cubase.track("Gtr 3") && s.cubase.device(s.two, 0)->state == "long");
}

// He has turned one of the values since: that one stays, all else goes back.
void movedSince()
{
    GuitarWorld s;
    s.run(s.copy(s.second()));
    s.settle();
    s.cubase.setPlain(s.two, kEq, "EQ 2 Gain", -8);
    s.cubase.channel(s.two).sends[1].level = -20;
    s.putBack();
    CHECK(s.plain(s.two, kEq, "EQ 2 Gain") == -8 && s.plain(s.two, kEq, "EQ 2 On") == 0 && s.cubase.channel(s.two).sends[1].level == -20 && s.cubase.device(s.two, 0)->state == "long" && s.w.windowState() == TaskState::PutBackPart);
}

// Put back, the same plug-in is in the insert as before: that is the old one, not the copy done again.
void backIsBack()
{
    GuitarWorld s;
    s.run(s.copy(s.second(), ",'what':['inserts']"));
    s.settle();
    s.putBack();
    s.settle();
    s.w.desk->history();                    // looks at the project again
    const Json steps = s.result()["steps"];
    CHECK(s.cubase.device(s.two, 0)->state == "long" && steps.items().size() == 3);
    for (const Json& step : steps.items()) CHECK(step["state"].str() == "put_back" && step["why"].isNull());
}

} // namespace

void channelCopyTests()
{
    copies();
    onlyParts();
    ontoNew();
    movedSince();
    backIsBack();
}
