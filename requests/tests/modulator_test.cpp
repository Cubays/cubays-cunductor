// modulator.add, .set and .remove, modulation.set and .remove, what goes with a plug-in and comes back, and the reading of it.
#include <algorithm>

#include "../src/list.h"
#include "../src/steps/modulator_kinds.h"
#include "chain_world.h"
#include "cunductor/modulation.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;
constexpr int kFirst = host::kModulatorSlot;

struct MoveWorld : ChainWorld {
    uint64_t lead = cubase.addTrack(C::kAudio, "Lead");
    std::string t = track("Lead");

    MoveWorld() { cubase.addInsert(lead, 0, "Filter"); }
    std::string filter() { return pluginIdOf(lead, 0); }
    C::Device* modulator(int i = 0) { return host::readSlot(cubase.channelOf(lead), kFirst + i)->device ? strip(kFirst + i) : nullptr; }
    C::Device* strip(int slot)
    {
        const auto d = std::find_if(cubase.strips.begin(), cubase.strips.end(), [&](const C::Device& x) { return x.slot == slot && x.channel == cubase.channelOf(lead); });
        return d == cubase.strips.end() ? nullptr : &*d;
    }
    std::string id(int i = 0) { return host::pluginId(host::readSlot(cubase.channelOf(lead), kFirst + i)->device); }
    std::string now(const char* value, int i = 0)
    {
        for (const host::ParameterPlace& p : host::parametersOf(host::readSlot(cubase.channelOf(lead), kFirst + i)->device))
            if (p.paramName == value) return host::readParameter(p).text;
        return "none";
    }
    std::string add(const std::string& rest) { return kindStep("modulator.add", "'track':'" + t + "'," + rest); }
    std::string cutoff() { return "'plugin':'" + filter() + "','parameter':" + std::to_string(C::kParam); }
    std::string of(const std::string& kind, const std::string& rest) { return kindStep(kind, "'modulator':'" + id() + "'" + (rest.empty() ? "" : "," + rest)); }
    bool has(const char* name) { return cubase.track(name) != nullptr; }
    Json read()
    {
        Request r;
        r.args.set("track", t);
        return channel(r)()->result;
    }
};

// What was asked for is what a new one has.
void addsOneAsItComes()
{
    MoveWorld s;
    s.run("[" + s.add("'modulator':'LFO','values':[['Waveform','Sine']]") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.stepState(0) == "done" && s.stepState(1) == "done");
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && !s.modulator());
}

// "Let the filter move with a slow LFO, one cycle in two bars."
void addsOne()
{
    MoveWorld s;
    s.run("[" + s.add("'modulator':'lfo','values':[['Note','2']],'moves':[{" + s.cutoff() + ",'depth':25},{'value':'volume','depth':-10,'polarity':'unipolar'}]") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.modulator() && s.now("Note") == "2" && s.cubase.modulated.size() == 2 && !s.cubase.mixed);
    if (s.cubase.modulated.size() != 2) return;
    CHECK(s.cubase.modulated[0].device == s.cubase.device(s.lead, 0)->id && s.cubase.modulated[0].depth == 0.25 && s.cubase.modulated[0].bothWays && s.cubase.modulated[0].on);
    CHECK(s.cubase.modulated[1].kind == C::Moves::kVolume && s.cubase.modulated[1].depth == -0.1 && !s.cubase.modulated[1].bothWays);
    CHECK(s.w.shown.steps.size() == 4 && s.w.shown.steps[2].title == "Filter (insert 1), Mix, LFO (modulator 1) on Lead" && s.step(2)["now"].str() == "25 %, Bipolar" && s.step(3)["now"].str() == "-10 %, Unipolar");

    const Json all = s.read()["modulators"];
    CHECK(all.items().size() == 1 && all.items()[0]["plugin"].str() == s.id() && all.items()[0]["name"].str() == "LFO" && all.items()[0]["moves"].items().size() == 2);
    CHECK(all.items()[0]["values"].dump().find("[\"Note\",\"2\"]") != std::string::npos && all.items()[0]["values"].dump().find("Retrigger\"") == std::string::npos);
    CHECK(all.items()[0]["moves"].items()[0].dump().find("\"name\":\"Mix\",\"set_to\":\"50 %\",\"depth\":25,\"polarity\":\"bipolar\"") != std::string::npos && all.items()[0]["moves"].items()[1]["value"].str() == "volume");

    s.settle();
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && !s.modulator() && s.cubase.modulated.empty() && !s.cubase.mixed);
}

void changesIt()
{
    MoveWorld s;
    s.run("[" + s.add("'modulator':'LFO','moves':[{" + s.cutoff() + ",'depth':25}]") + "]");
    s.settle();
    s.w.goesOn = false;
    s.run("[" + s.of("modulator.set", "'values':[['Waveform','Saw'],['note','1/4']],'bypass':true") + "," + s.of("modulation.set", s.cutoff() + ",'depth':-50,'polarity':'unipolar'") + "," + s.of("modulation.set", "'value':'send','send':2,'depth':10") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.now("Waveform") == "Saw" && s.now("Note") == "1/4" && s.modulator()->bypassed && !s.cubase.mixed);
    CHECK(s.cubase.modulated.size() == 2 && s.cubase.modulated[0].depth == -0.5 && !s.cubase.modulated[0].bothWays && s.cubase.modulated[1].kind == C::Moves::kSendLevel && s.cubase.modulated[1].number == 1);
    CHECK(s.w.shown.steps[1].summary == "25 %, Bipolar to -50 %, Unipolar");
    s.settle();
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.now("Waveform") == "Sine" && s.now("Note") == "1/2" && !s.modulator()->bypassed && s.cubase.modulated.size() == 1 && s.cubase.modulated[0].depth == 0.25 && s.cubase.modulated[0].bothWays);

    s.settle();
    s.run("[" + s.of("modulation.set", s.cutoff() + ",'on':false") + "]");
    CHECK(!s.cubase.modulated[0].on && s.cubase.modulated[0].depth == 0.25 && s.step(0)["now"].str() == "25 %, Bipolar, Off");
    s.settle();
    s.run("[" + s.of("modulation.remove", s.cutoff()) + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.modulated.empty() && s.step(0)["now"].str() == "None");
    s.settle();
    s.putBack();
    CHECK(s.cubase.modulated.size() == 1 && !s.cubase.modulated[0].on && s.cubase.modulated[0].depth == 0.25);
}

// Gone and put back: the modulator with its values and all it moves, also what he connected and no step can; and a plug-in it moves.
void comesBack()
{
    MoveWorld s;
    s.run("[" + s.add("'modulator':'LFO','values':[['Note','2']],'moves':[{" + s.cutoff() + ",'depth':25}]") + "]");
    s.settle();
    s.w.goesOn = false;
    s.cubase.modulated.push_back({ s.modulator()->id, C::Moves::kOther, s.cubase.channelOf(s.lead), 0x1000, 0.5, false, true });
    s.run("[" + s.of("modulator.remove", "") + "]");
    CHECK(s.w.windowState() == TaskState::Done && !s.modulator() && s.cubase.modulated.empty() && s.step(0)["note"].str() == "Its modulation goes with it. Put back sets it again");
    s.settle();
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.modulator() && s.now("Note") == "2" && s.cubase.modulated.size() == 2 && s.cubase.modulated[0].modulator == s.modulator()->id && s.cubase.modulated[0].depth == 0.25 && s.step(0)["why"].isNull());
    CHECK(s.cubase.modulated[1].kind == C::Moves::kOther && s.cubase.modulated[1].number == 0x1000 && !s.cubase.mixed);

    s.settle();
    s.cubase.device(s.lead, 0)->value = 0.3;
    s.run("[" + kindStep("insert.remove", "'plugin':'" + s.filter() + "'") + "]");
    CHECK(s.cubase.modulated.size() == 1);
    s.settle();
    s.putBack();
    CHECK(s.cubase.device(s.lead, 0) && s.cubase.modulated.size() == 2 && s.cubase.modulated[1].device == s.cubase.device(s.lead, 0)->id && s.cubase.device(s.lead, 0)->value == 0.3 && s.step(0)["why"].isNull());
}

// What a modulator moves is still set as any other value, and put back to what it was set to.
void setWhileMoved()
{
    MoveWorld s;
    s.run("[" + s.add("'modulator':'LFO','moves':[{" + s.cutoff() + ",'depth':25},{'value':'volume','depth':10}]") + "]");
    s.settle();
    s.w.goesOn = false;
    s.run("[" + kindStep("parameter.set", s.cutoff() + ",'to':'70 %'") + "," + kindStep("mix.set", "'track':'" + s.t + "','volume':'-8 dB'") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.device(s.lead, 0)->value == 0.7 && s.cubase.channel(s.lead).volume == -8 && s.w.shown.steps[0].summary == "50 % to 70 %");
    s.settle();
    s.putBack();
    CHECK(s.cubase.device(s.lead, 0)->value == 0.5 && s.cubase.channel(s.lead).volume == 0);
}

void movedSince()
{
    MoveWorld s;
    s.run("[" + s.add("'modulator':'LFO','moves':[{" + s.cutoff() + ",'depth':25}]") + "]");
    s.settle();
    s.w.goesOn = false;
    s.run("[" + s.of("modulation.set", s.cutoff() + ",'depth':40") + "]");
    s.settle();
    s.cubase.modulated[0].depth = 0.6;
    s.putBack();
    CHECK(s.stepState(0) == "changed_since" && s.cubase.modulated[0].depth == 0.6 && s.step(0)["now"].str() == "60 %, Bipolar");
}

void refusals()
{
    MoveWorld s;
    s.cubase.addTrack(C::kMidi, "Keys");
    s.cubase.addTrack(C::kAudio, "Vox");
    CHECK(s.refused("[" + s.add("'modulator':'Wobbler'") + "]").starts_with("no_such_modulator: ") && s.refusal["choices"].dump() == "[\"LFO\",\"Envelope Follower\",\"Shaper\"]");
    CHECK(s.refused("[" + s.add("'modulator':'LFO','values':[['Note','1/3']]") + "]").starts_with("bad_value: \"Note\" of LFO can be 16, 12, "));
    CHECK(s.refused("[" + s.add("'modulator':'LFO','values':[['Speed','1']]") + "]").starts_with("bad_value: "));
    CHECK(s.refused("[" + s.add("'modulator':'LFO','moves':[{" + s.cutoff() + "}]") + "]").starts_with("bad_step: ") && s.refused("[" + s.add("'modulator':'LFO','moves':[{'value':'volume','depth':120}]") + "]").starts_with("bad_step: "));
    CHECK(s.refused("[" + s.add("'modulator':'LFO','moves':[{'value':'send','send':9,'depth':12}]") + "]").starts_with("no_such_send: "));
    CHECK(s.refused("[" + kindStep("modulator.add", "'track':'" + s.track("Vox") + "','modulator':'LFO','moves':[{" + s.cutoff() + ",'depth':25}]") + "]").starts_with("other_track: "));
    CHECK(s.refused("[" + kindStep("modulator.add", "'track':'" + s.track("Keys") + "','modulator':'LFO'") + "]").starts_with("no_slot: "));
    CHECK(s.refused("[" + kindStep("modulator.remove", "'modulator':'" + s.filter() + "'") + "]").starts_with("wrong_kind: "));

    s.run("[" + s.add("'modulator':'LFO','moves':[{" + s.cutoff() + ",'depth':25}]") + "]");
    s.settle();
    s.w.goesOn = false;
    CHECK(s.refused("[" + s.of("modulation.set", s.cutoff() + ",'depth':25") + "]").starts_with("no_change: ") && s.refused("[" + s.of("modulation.remove", "'value':'pan'") + "]").starts_with("no_change: "));
    CHECK(s.refused("[" + s.of("modulation.set", "'value':'pan'") + "]").starts_with("bad_step: "));
    CHECK(s.refused("[" + s.of("modulation.set", "'plugin':'" + s.id() + "','parameter':2,'depth':25") + "]").starts_with("cannot_be_modulated: "));
    CHECK(s.refused("[" + kindStep("insert.remove", "'plugin':'" + s.id() + "'") + "]").starts_with("wrong_kind: "));
    CHECK(s.refused("[" + s.of("modulator.remove", "") + "," + s.of("modulation.set", s.cutoff() + ",'depth':50") + "]").starts_with("twice: "));
    for (int i = 1; i < 8; ++i) s.run("[" + s.add("'modulator':'LFO'") + "]"), s.settle(), s.w.goesOn = false;
    CHECK(s.modulator(7) && s.refused("[" + s.add("'modulator':'LFO'") + "]").starts_with("no_slot: "));
}

// On a track of the same task: after its row in the Edit History is made, and with it the track goes at once.
void onNewTrack()
{
    MoveWorld s;
    s.run("[{'kind':'track.create','type':'audio','name':'Pad','as':'$pad'}," + kindStep("modulator.add", "'track':'$pad','modulator':'LFO','moves':[{'value':'pan','depth':30}]") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.modulated.size() == 1 && !s.cubase.mixed);
    s.settle();
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.cubase.modulated.empty() && !s.has("Pad"));
}

// Cubase is still in a change of the MixConsole: nothing goes into the Edit History before that is over.
void waitsForMixer()
{
    MoveWorld s;
    CHECK(s.propose("[{'kind':'track.create','type':'audio','name':'Pad'}]")["state"].str() == "running");
    s.cubase.noting = 20;
    s.w.desk->tick();
    CHECK(!s.has("Pad"));
    s.w.click();
    s.settle();
    CHECK(s.w.windowState() == TaskState::Done && s.has("Pad"));
}

void kinds()
{
    ChainWorld s;
    Request r;
    r.args.set("what", "modulators");
    const Json found = find(r)()->result;
    CHECK(found["total"].intOr(0) == 3 && found["modulators"].items()[0]["modulator"].str() == "LFO" && found["modulators"].items()[2]["in_window"].str() == "curve");
    CHECK(modulatorList().size() == 12 && modulatorCalled("sample&hold") && !modulatorCalled("Echo"));
}

} // namespace

void modulatorTests()
{
    addsOne();
    addsOneAsItComes();
    changesIt();
    comesBack();
    setWhileMoved();
    movedSince();
    refusals();
    onNewTrack();
    waitsForMixer();
    kinds();
}
