// eq.set, pre.set and strip.set, and the request "channel" that reads the same.
#include <cmath>

#include "../src/list.h"
#include "chain_world.h"
#include "cunductor/mixer.h"
#include "cunductor/strip.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;
constexpr int kEq = host::kEqSlot, kPre = host::kPreSlot, kComp = host::kCompressorSlot;

struct StripWorld : ChainWorld {
    uint64_t bass = cubase.addTrack(C::kAudio, "Bass");
    std::string t = track("Bass");

    std::string on(const std::string& kind, const std::string& rest) { return kindStep(kind, "'track':'" + t + "'," + rest); }
    bool is(int slot, const char* param, double value) { return std::fabs(cubase.plain(bass, slot, param) - value) < 0.05 + 0.01 * std::fabs(value); }       // what the text shows
    Json read()
    {
        Request r;
        r.args.set("track", t);
        return channel(r)()->result;
    }
};

void eqBand()
{
    StripWorld s;
    s.run("[" + s.on("eq.set", "'band':2,'freq':'250 Hz','gain':'-3 dB','q':2") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.is(kEq, "EQ 2 On", 1) && s.is(kEq, "EQ 2 Freq", 250) && s.is(kEq, "EQ 2 Gain", -3) && s.is(kEq, "EQ 2 Q", 2) && !s.cubase.mixed);
    CHECK(s.w.shown.steps[0].title == "Band 2, EQ on Bass" && s.w.shown.steps[0].summary == "Off, 800.0Hz, 0.0dB, Q 1.0 to On, 250.0Hz, -3.0dB, Q 2.0" && s.step(0)["now"].str() == "On, 250.0Hz, -3.0dB, Q 2.0");
    CHECK(s.is(kEq, "EQ 2 Type", 1) && s.is(kEq, "EQ 1 On", 0) && s.is(kEq, "EQ 3 Freq", 2000));
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.is(kEq, "EQ 2 On", 0) && s.is(kEq, "EQ 2 Freq", 800) && s.is(kEq, "EQ 2 Gain", 0) && s.is(kEq, "EQ 2 Q", 1) && !s.cubase.mixed);

    s.run("[" + s.on("eq.set", "'band':1,'type':'High Pass II','freq':'0.08 kHz'") + "," + s.on("eq.set", "'band':4,'gain':'2 dB','on':false") + "," + s.on("eq.set", "'bypass':true") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.is(kEq, "EQ 1 Type", 3) && s.is(kEq, "EQ 1 On", 1) && s.is(kEq, "EQ 4 On", 0) && s.is(kEq, "EQ 4 Gain", 2) && s.is(kEq, "Bypass", 1));
    CHECK(s.refused("[" + s.on("eq.set", "'bypass':true") + "]").starts_with("no_change: ") && s.refused("[" + s.on("eq.set", "'band':4,'gain':'2 dB','on':false") + "]").starts_with("no_change: "));
    s.run("[" + s.on("eq.set", "'band':3,'gain':'1 dB'") + "]");
    CHECK(s.step(0).has("bypassed"));

    CHECK(s.refused("[" + s.on("eq.set", "'band':5,'gain':'1 dB'") + "]").starts_with("no_such_band: "));
    CHECK(s.refused("[" + s.on("eq.set", "'gain':'1 dB'") + "]").starts_with("bad_step: ") && s.refused("[" + s.on("eq.set", "'band':1") + "]").starts_with("bad_step: "));
    CHECK(s.refused("[" + s.on("eq.set", "'band':2,'type':'High Pass II'") + "]").starts_with("bad_value: ") && s.refusal["choices"].dump() == "[\"Parametric I\",\"Parametric II\"]");
    CHECK(s.refused("[" + s.on("eq.set", "'band':2,'gain':'40 dB'") + "]") == "bad_value: \"gain\" goes from \"-24.0dB\" to \"24.0dB\", not \"40 dB\".");
    CHECK(s.refused("[" + s.on("eq.set", "'band':2,'gain':'4 dB'") + "," + s.on("eq.set", "'band':2,'gain':'5 dB'") + "]").starts_with("twice: "));
    s.cubase.addTrack(C::kMidi, "Keys");
    CHECK(s.refused("[" + kindStep("eq.set", "'track':'" + s.track("Keys") + "','band':2,'gain':'4 dB'") + "]").starts_with("no_strip: "));
}

// What he has moved since stays, the rest goes back; agreed, all goes back.
void eqMovedSince()
{
    for (const bool agreed : { false, true }) {
        StripWorld s;
        s.run("[" + s.on("eq.set", "'band':2,'freq':'250 Hz','gain':'-3 dB'") + "]");
        s.cubase.setPlain(s.bass, kEq, "EQ 2 Gain", -6);
        s.settle();
        if (agreed) {
            s.w.desk->goBack(kStudio, "r1", { true, {} });
            for (int i = 0; i < 100 && !(*s.w.desk->backResult("r1"))["over"].boolOr(false); ++i) s.w.run(), s.later();
        } else {
            s.putBack();
        }
        CHECK(s.is(kEq, "EQ 2 Freq", 800) && s.is(kEq, "EQ 2 On", 0) && s.is(kEq, "EQ 2 Gain", agreed ? 0 : -6));
    }
    // ... or before it began: nothing is written.
    {
        StripWorld s;
        CHECK(s.propose("[" + s.on("eq.set", "'band':2,'freq':'250 Hz'") + "]")["state"].str() == "running");
        s.cubase.setPlain(s.bass, kEq, "EQ 2 Freq", 500);
        s.w.click();
        CHECK(s.w.windowState() == TaskState::Refused && s.is(kEq, "EQ 2 Freq", 500) && s.is(kEq, "EQ 2 On", 0));
    }
    // All of it is his now.
    StripWorld s;
    s.run("[" + s.on("eq.set", "'band':2,'on':true") + "," + s.on("eq.set", "'band':3,'gain':'2 dB','on':false") + "]");
    s.cubase.setPlain(s.bass, kEq, "EQ 3 Gain", 5);
    s.settle();
    s.putBack();
    CHECK(s.is(kEq, "EQ 3 Gain", 5) && s.is(kEq, "EQ 2 On", 0) && s.stepState(1) == "changed_since");
}

void underACurve()
{
    StripWorld s;
    const uint64_t eq = s.cubase.strip(s.bass, kEq)->id;
    s.cubase.track(s.bass)->curves.push_back({ 6, eq, 0, 33, { { 0, 0.25 }, { 8, 0.75 } } });       // the gain of band 3
    s.cubase.readOn.insert("plug-in " + std::to_string(eq));
    CHECK(s.refused("[" + s.on("eq.set", "'band':3,'gain':'1 dB'") + "]").starts_with("automation_holds: "));
    CHECK(s.read()["eq"]["bands"].items()[2]["gain"].str().ends_with("at the cursor (a curve moves it)"));
    s.run("[" + s.on("eq.set", "'band':3,'freq':'3 kHz'") + "]");
    CHECK(s.is(kEq, "EQ 3 Freq", 3000));
}

void pre()
{
    StripWorld s;
    s.run("[" + s.on("pre.set", "'low_cut':'100 Hz','low_cut_slope':'24 dB','gain':'-3 dB','phase':true") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.is(kPre, "LC-On", 1) && s.is(kPre, "LC-Freq", 100) && s.is(kPre, "LC-Slope", 2) && s.is(kPre, "PreGain", -3) && s.is(kPre, "Phase", 1) && s.is(kPre, "HC-On", 0));
    CHECK(s.w.shown.steps[0].title == "Pre on Bass" && s.step(0)["now"].str() == "Gain -3.0dB, Phase On, Low Cut On, 100.0Hz, 24 dB/Oct");
    s.putBack();
    CHECK(s.is(kPre, "LC-On", 0) && s.is(kPre, "LC-Freq", 20) && s.is(kPre, "LC-Slope", 4) && s.is(kPre, "PreGain", 0) && s.is(kPre, "Phase", 0) && !s.cubase.mixed);

    s.run("[" + s.on("pre.set", "'high_cut':'12 kHz'") + "]");
    s.run("[" + s.on("pre.set", "'high_cut':'off'") + "]");
    CHECK(s.is(kPre, "HC-On", 0) && s.is(kPre, "HC-Freq", 12000));
    s.run("[" + s.on("pre.set", "'high_cut':'on','bypass':true") + "]");
    CHECK(s.is(kPre, "HC-On", 1) && s.is(kPre, "Bypass", 1));
    CHECK(s.refused("[" + s.on("pre.set", "'low_cut_slope':'18 dB'") + "]").starts_with("bad_value: ") && s.refusal["choices"].items().size() == 5);
    CHECK(s.refused("[" + s.on("pre.set", "'low_cut':'5 Hz'") + "]").starts_with("bad_value: ") && s.refused("[" + s.on("pre.set", "'low_cut':'hum'") + "]").starts_with("bad_value: "));
    CHECK(s.refused("[" + s.on("pre.set", "'x':1") + "]").starts_with("bad_step: "));
}

// Loaded and set in one step of the client; put back takes it out.
void loadsModule()
{
    StripWorld s;
    s.run("[" + s.on("strip.set", "'module':'tube compressor','values':[['drive','2 dB'],['Mix','40 %'],['High Ratio','On']]") + "]");
    const auto* comp = s.cubase.strip(s.bass, kComp);
    CHECK(s.w.windowState() == TaskState::Done && comp && comp->name == "Tube Compressor" && s.is(kComp, "Drive", 2) && s.is(kComp, "Mix", 40) && s.is(kComp, "High Ratio", 1) && !s.cubase.mixed);
    const Json steps = s.result()["steps"];
    CHECK(s.w.shown.steps[0].title == "Compressor on Bass" && steps.items()[1]["wanted"].str() == "Drive 2 dB, Mix 40 %, High Ratio On" && steps.items()[1]["now"].str() == "Drive 2.0 dB, Mix 40.0 %, High Ratio On");
    CHECK(steps.items().size() == 2 && steps.items()[1]["step"].intOr(0) == 1 && comp && steps.items()[0]["id"].str() == host::pluginId(comp->id));
    s.settle();
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && !s.cubase.strip(s.bass, kComp) && !s.cubase.mixed);
}

void changesModule()
{
    StripWorld s;
    s.cubase.addModule(s.bass, "Standard Compressor");
    s.cubase.setPlain(s.bass, kComp, "Threshold", -30);
    s.run("[" + s.on("strip.set", "'place':'compressor','values':[['threshold','-24 dB'],['Ratio','3']]") + "," + s.on("strip.set", "'place':'gate','module':'Noise Gate','bypass':true") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.is(kComp, "Threshold", -24) && s.is(kComp, "Ratio", 3) && s.cubase.strip(s.bass, host::kGateSlot)->bypassed);
    s.settle();
    s.putBack();
    CHECK(s.is(kComp, "Threshold", -30) && s.is(kComp, "Ratio", 2) && !s.cubase.strip(s.bass, host::kGateSlot) && !s.cubase.mixed);

    // Another one in its place, and back with its settings.
    s.settle();
    s.run("[" + s.on("strip.set", "'module':'Tube Compressor'") + "]");
    CHECK(s.cubase.strip(s.bass, kComp)->name == "Tube Compressor");
    s.settle();
    s.putBack();
    CHECK(s.cubase.strip(s.bass, kComp)->name == "Standard Compressor" && s.is(kComp, "Threshold", -30));

    s.settle();
    s.run("[" + s.on("strip.set", "'place':'compressor','bypass':true") + "]");
    CHECK(s.cubase.strip(s.bass, kComp)->bypassed);
    s.settle();
    s.run("[" + s.on("strip.set", "'place':'compressor','module':'none'") + "]");
    CHECK(!s.cubase.strip(s.bass, kComp));
    s.settle();
    s.putBack();
    CHECK(s.cubase.strip(s.bass, kComp) && s.cubase.strip(s.bass, kComp)->bypassed && s.is(kComp, "Threshold", -30));

    CHECK(s.refused("[" + s.on("strip.set", "'module':'Tube Compressor','values':[['Drive','9 dB']]") + "]") == "bad_value: \"Drive\" of Tube Compressor can be 1 to 6 dB.");
    CHECK(s.refused("[" + s.on("strip.set", "'module':'Tube Compressor','values':[['Glow','9 dB']]") + "]").starts_with("bad_value: "));
    CHECK(s.refused("[" + s.on("strip.set", "'place':'compressor','values':[['Glow','9 dB']]") + "]").starts_with("bad_value: ") && s.refusal["choices"].dump().find("Threshold") != std::string::npos);
    CHECK(s.refused("[" + s.on("strip.set", "'place':'gate','module':'Tube Compressor'") + "]").starts_with("no_such_module: ") && s.refused("[" + s.on("strip.set", "'module':'Fairchild'") + "]").starts_with("no_such_module: "));
    CHECK(s.refused("[" + s.on("strip.set", "'place':'tools','values':[['Reduction','5 dB']]") + "]").starts_with("empty_place: ") && s.refused("[" + s.on("strip.set", "'place':'eq','bypass':true") + "]").starts_with("no_such_place: "));
    CHECK(s.refused("[" + s.on("strip.set", "'place':'tools','module':'none'") + "]").starts_with("no_change: "));
}

// Set, then the module goes in a later round and comes back: the older round still knows it. One he puts there himself is another one.
void moduleComesBack()
{
    for (const bool his : { false, true }) {
        StripWorld s;
        s.cubase.addModule(s.bass, "Tube Compressor");
        s.run("[" + s.on("strip.set", "'place':'compressor','values':[['Drive','4 dB']]") + "]");
        const std::string first = s.key;
        s.w.finish();
        s.settle();
        s.run("[" + s.on("strip.set", "'place':'compressor','module':'none'") + "]");
        s.w.finish();
        s.settle();
        if (his) {
            s.cubase.addModule(s.bass, "Tube Compressor");
            s.cubase.setPlain(s.bass, kComp, "Drive", 4);
        } else {
            s.putBack();
            s.settle();
        }
        s.w.desk->goBack(kStudio, "r1", { true, {} });
        for (int i = 0; i < 100 && !(*s.w.desk->backResult("r1"))["over"].boolOr(false); ++i) s.w.run(), s.later();
        CHECK(s.is(kComp, "Drive", his ? 4 : 1) && (s.w.status(first)["steps"].items()[0]["state"].str() == "put_back") == !his);
    }
}

// A track of the same task, which has no EQ to ask yet.
void newTrack()
{
    StripWorld s;
    s.run("[{'kind':'track.create','type':'audio','name':'Pad','as':'$pad'},{'kind':'eq.set','track':'$pad','band':4,'gain':'2 dB'},{'kind':'pre.set','track':'$pad','low_cut':'120 Hz'},"
          "{'kind':'strip.set','track':'$pad','module':'DeEsser','values':[['Reduction','6 dB']]}]");
    const auto* pad = s.cubase.track("Pad");
    CHECK(s.w.windowState() == TaskState::Done && pad);
    if (!pad) return (void)printf("  %s\n", s.result().dump().c_str());
    CHECK(std::fabs(s.cubase.plain(pad->handle, kEq, "EQ 4 Gain") - 2) < 0.05 && s.cubase.plain(pad->handle, kPre, "LC-On") == 1 && std::fabs(s.cubase.plain(pad->handle, kPre, "LC-Freq") - 120) < 1);
    CHECK(s.cubase.strip(pad->handle, host::kToolsSlot) && std::fabs(s.cubase.plain(pad->handle, host::kToolsSlot, "Reduction") - 6) < 0.05);
    s.settle();
    s.putBack();
    CHECK(!s.cubase.track("Pad"));
}

void reads()
{
    StripWorld s;
    s.cubase.addModule(s.bass, "Tube Compressor");
    s.cubase.setPlain(s.bass, kEq, "EQ 2 On", 1);
    s.cubase.setPlain(s.bass, kEq, "EQ 2 Freq", 250);
    s.cubase.setPlain(s.bass, kPre, "LC-On", 1);
    const Json r = s.read();
    const Json band = r["eq"]["bands"].items()[1];
    CHECK(band["on"].boolOr(false) && band["freq"].str() == "250.0Hz" && band["type"].str() == "Parametric II" && r["pre"]["low_cut"]["on"].boolOr(false) && !r["pre"]["high_cut"]["on"].boolOr(true));
    CHECK(r["strip"].items().size() == 6 && r["strip"].items()[1]["module"].str() == "Tube Compressor" && r["strip"].items()[1]["values"].dump().find("[\"Drive\",\"1.0 dB\"]") != std::string::npos);
    CHECK(r["strip"].items()[1]["values"].dump().find("Gain Red Reset") == std::string::npos && r["strip"].items()[0]["can_be"].dump() == "[\"Noise Gate\"]");
    Request find;
    find.op = "find";
    find.args.set("what", "strip");
    const Json modules = requests::find(find)()->result;
    CHECK(modules["total"].intOr(0) == 6 && modules["modules"].items()[2]["module"].str() == "Tube Compressor" && modules["modules"].items()[2]["values"].items()[0].dump() == "[\"Drive\",\"1 to 6 dB\",\"1 dB\"]");
    const host::StripInUse now = host::stripInUse(host::channelOf(s.bass));
    CHECK(now.eq && now.pre && now.modules == std::vector<std::string>{ "Tube Compressor" });
    const host::StripInUse none = host::stripInUse(host::channelOf(s.cubase.addTrack(C::kAudio, "Vox")));
    CHECK(!none.eq && !none.pre && none.modules.empty());
}

} // namespace

void stripStepsTests()
{
    eqBand();
    eqMovedSince();
    underACurve();
    pre();
    loadsModule();
    changesModule();
    moduleComesBack();
    newTrack();
    reads();
}
