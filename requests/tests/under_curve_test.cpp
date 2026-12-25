// A round goes back while a curve moves the values it has set: that is no change of his, and nothing stays where the curve had it.
#include <cmath>

#include "chain_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;

bool at(double a, double b) { return std::fabs(a - b) < 0.01; }

constexpr char kFade[] = "'points':[[2,1,-6],[6,1,-26]]";     // -16 dB at bar 4
constexpr double kMiddle = 12;

struct Fader : ChainWorld {
    uint64_t vox = cubase.addTrack(C::kAudio, "Vox");
    Fader()
    {
        cubase.cursor = kMiddle;
        volume() = 5.65;
    }
    double& volume() { return cubase.channel(vox).volume; }
    std::string set(const std::string& what = "'volume':'-6'") { return "{'kind':'mix.set','track':'" + track("Vox") + "'," + what + "}"; }
    std::string curve(const std::string& points = kFade, const std::string& value = "volume") { return "{'kind':'automation.write','track':'" + track("Vox") + "','value':'" + value + "'," + points + "}"; }
    void next(const std::string& steps)
    {
        run("[" + steps + "]");
        w.finish();
        cubase.turn();
    }
    // His row on top: Cubase's Undo cannot take it, every step goes by itself.
    void hisRow() { cubase.edit("His", [](C& c) { c.addTrack(C::kAudio, "New"); }); }
    Json back(const std::string& round, bool alone = false)
    {
        if (alone) w.desk->putBack((uint64_t)std::stoi(round.substr(1)));
        else w.desk->goBack(kStudio, round);
        w.run();
        cubase.turn();
        return *w.desk->backResult(round);
    }
    void plays()
    {
        w.turn = [this] {
            cubase.cursor = cubase.cursor > 20 ? 4 : cubase.cursor + 0.7;
            cubase.turn();
        };
        cubase.playing = true;
    }
};

bool clean(const Json& j) { return j["state"].str() == "put_back" && j["held_back"].items().empty() && j["overwrote"].items().empty(); }

void valueAndCurve()
{
    for (const bool alone : { false, true })
        for (const bool playing : { false, true })
            for (const bool twoRounds : { false, true }) {
                Fader s;
                if (playing) s.plays();
                if (twoRounds) s.next(s.set()), s.next(s.curve());
                else s.next(s.set() + "," + s.curve());
                CHECK(s.volume() < -6.01 && s.cubase.curve(s.vox, 1) && (playing || at(s.volume(), -16)));
                for (int i = 0; i < 5; ++i) s.w.turn(), s.w.desk->showPanel();
                CHECK((*s.w.desk->history(twoRounds ? "r2" : "r1", false))["changes"].items().back()["state"].str() == "done");
                if (alone) s.hisRow();
                if (twoRounds) {
                    CHECK(clean(s.back("r2", alone)) && at(s.volume(), -6) && (!s.cubase.curve(s.vox, 1) || s.cubase.curve(s.vox, 1)->points.empty()));
                    CHECK((*s.w.desk->history("r1", false))["changes"].items()[0]["state"].str() == "done");
                }
                const Json j = s.back("r1", alone);
                CHECK(clean(j) && at(s.volume(), 5.65) && s.cubase.readOn.empty());
                if (!clean(j) || !at(s.volume(), 5.65)) printf("  alone %d playing %d rounds %d: %.2f %s\n", alone, playing, twoRounds + 1, s.volume(), j.dump().c_str());
            }
}

// Only a curve: the fader is where he had it, not where the curve let go of it.
void onlyTheCurve()
{
    for (const bool alone : { false, true }) {
        Fader s;
        s.next(s.curve());
        CHECK(at(s.volume(), -16));
        if (alone) s.hisRow();
        CHECK(clean(s.back("r1", alone)) && at(s.volume(), 5.65));
    }
}

// While the curve of a later round is there the older value cannot come back, and nobody says that he has changed it.
void theOlderRoundFirst()
{
    Fader s;
    s.next(s.set());
    s.next(s.curve());
    for (const bool everything : { false, true }) {
        s.w.desk->goBack(kStudio, "r1", { everything, {} });
        s.w.run();
        const Json j = *s.w.desk->backResult("r1");
        const Json& held = j["held_back"].items()[0];
        CHECK(j["state"].str() == "not_put_back" && held["state"].str() == "kept" && held["why"].str().find("utomation controls this value now") != std::string::npos && !held["with_consent"].boolOr(true) && held["now"].isNull());
    }
    CHECK(at(s.volume(), -16) && clean(s.back("r2")) && at(s.volume(), -6) && clean(s.back("r1")) && at(s.volume(), 5.65));
}

// The curve goes through the value from before the round just now: that does not undo the round.
void throughTheOldValue()
{
    Fader s;
    s.volume() = -16;
    s.next(s.set());
    s.next(s.curve());
    CHECK(at(s.volume(), -16));
    s.w.desk->showPanel();
    CHECK((*s.w.desk->history("r1", false))["changes"].items()[0]["state"].str() == "done");
    CHECK(clean(s.back("r2")) && at(s.volume(), -6) && clean(s.back("r1")) && at(s.volume(), -16));
}

// A curve that was there before.
void hisCurve()
{
    for (const bool readOn : { true, false })
        for (const bool alone : { false, true }) {
            Fader s;
            s.cubase.track(s.vox)->curves.push_back({ 1, 0, 0, 0, { { 0, 0.5 }, { 40, 0.75 } } });
            const std::string read = "channel " + std::to_string(s.cubase.track(s.vox)->channel);
            if (readOn) s.cubase.readOn = { read };
            s.cubase.turn();
            const double was = s.volume();
            CHECK(at(was, 5.65) == !readOn);
            s.next(readOn ? s.curve() : s.set() + "," + s.curve());
            CHECK(at(s.volume(), -16));
            if (alone) s.hisRow();
            const int writes = s.cubase.writes;
            CHECK(clean(s.back("r1", alone)) && at(s.volume(), was) && s.cubase.track(s.vox)->curves[0].points.size() == 2);
            CHECK(s.cubase.readOn.empty() == !readOn && (!readOn || s.cubase.writes == writes));
        }
    Fader s;                            // what his curve gave at the cursor is no value to go back to, also when he switches it off
    s.cubase.track(s.vox)->curves.push_back({ 1, 0, 0, 0, { { 0, 0.5 }, { 40, 0.75 } } });
    s.cubase.readOn = { "channel " + std::to_string(s.cubase.track(s.vox)->channel) };
    s.cubase.turn();
    s.next(s.curve());
    s.cubase.readOn.clear();
    s.back("r1");
    CHECK(at(s.volume(), -16) && !s.cubase.writes);
}

// He switches Read off: the fader stands where the curve let go of it, and that is not his. What he sets then is.
void readOff()
{
    for (const bool alone : { false, true }) {
        Fader s;
        s.next(s.set() + "," + s.curve());
        s.cubase.readOn.clear();
        if (alone) s.hisRow();
        CHECK(clean(s.back("r1", alone)) && at(s.volume(), 5.65));

        Fader h;
        h.next(h.set() + "," + h.curve());
        h.cubase.readOn.clear();
        h.volume() = -10.9;
        if (alone) h.hisRow();
        const Json j = h.back("r1", alone);
        CHECK(at(h.volume(), -10.9) && j["state"].str() == "partly_put_back" && j["held_back"].items()[0]["now"].str() == "-10.90 dB" && j["held_back"].items()[0]["with_consent"].boolOr(false));
        CHECK(!h.cubase.curve(h.vox, 1) || h.cubase.curve(h.vox, 1)->points.empty());
        h.w.desk->goBack(kStudio, "r1", { true, {} });
        h.w.run();
        CHECK(at(h.volume(), 5.65));

        Fader older;                    // the curve is of a later round, and stays
        older.next(older.set());
        older.next(older.curve());
        older.cubase.readOn.clear();
        older.w.desk->putBack(1);
        older.w.run();
        CHECK(at(older.volume(), 5.65) && clean(*older.w.desk->backResult("r1")));
    }
}

// Setting a value that a curve moves is refused at Apply. A put back sets values too, and begins while the curve is still there.
void notAsAtApply()
{
    for (const bool alone : { false, true })
        for (const bool everything : { false, true }) {
            Fader s;
            const uint64_t hall = s.cubase.addTrack(C::kFx, "Hall"), lead = s.cubase.addTrack(C::kInstrument, "Lead");
            s.cubase.channel(s.vox).sends[1] = { true, false, -3, 6.02, "", { host::Destination::Kind::Fx, "Hall", hall, 0 } };
            s.cubase.addInstrument(lead, "Synth", 0.25);
            const std::string of = "'plugin':'" + host::pluginsOf(lead).instrument->id + "','parameter':7,", send = "{'kind':'send.set','track':'" + s.track("Vox") + "','send':2,'level':'-12 dB'}",
                              knob = "{'kind':'parameter.set'," + of + "'to':'60'}";
            s.next("{'kind':'track.rename','track':'" + s.track("Hall") + "','name':'Room'}," + s.set() + "," + send + "," + knob + "," + s.curve() + "," + s.curve("'send':2," + std::string(kFade), "send") +
                   ",{'kind':'automation.write'," + of + "'points':[[2,1,0.4],[6,1,1]]}");
            const auto level = [&] { return s.cubase.channel(s.vox).sends[1].level; };
            const auto value = [&] { return s.cubase.device(lead)->value; };
            CHECK(s.w.windowState() == TaskState::Done && at(s.volume(), -16) && at(level(), -16) && at(value(), 0.7));
            CHECK(s.refused("[" + s.set("'volume':'-9'") + "]").starts_with("automation_holds") && s.refused("[" + send + "]").starts_with("automation_holds"));
            if (alone) s.hisRow();
            if (everything) s.w.desk->goBack(kStudio, "r1", { true, {} }), s.w.run();
            CHECK(clean(everything ? *s.w.desk->backResult("r1") : s.back("r1", alone)) && at(s.volume(), 5.65) && at(level(), -3) && at(value(), 0.25) && s.cubase.track("Hall"));
        }
}

// The step that sets the value stands behind something the curve is written with: it is still written before the curve.
void inTheOrderOfTheTask()
{
    Fader s;
    const std::string made = "{'kind':'track.create','type':'instrument','name':'Pad','as':'$p'},{'kind':'mix.set','track':'$p','volume':'-6'},{'kind':'automation.write','track':'$p','value':'volume'," + std::string(kFade) + "}";
    s.next(made);
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.track("Pad") && at(s.cubase.channel(s.cubase.track("Pad")->handle).volume, -16));
    CHECK(clean(s.back("r1")) && !s.cubase.track("Pad"));

    s.next("{'kind':'track.rename','track':'" + s.track("Vox") + "','name':'Voice'},{'kind':'mix.set','track':'" + s.track("Vox") + "','pan':'L20'},{'kind':'automation.write','track':'" + s.track("Vox") + "','value':'pan','points':[[1,1,0],[9,1,100]]}");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.channel(s.vox).pan > 1);
    CHECK(clean(s.back("r2")) && s.cubase.channel(s.vox).pan == 0 && s.cubase.track("Vox"));
}

void sendsAndParameters()
{
    for (const bool alone : { false, true }) {
        Fader s;
        const uint64_t hall = s.cubase.addTrack(C::kFx, "Hall");
        s.cubase.channel(s.vox).sends[1] = { true, false, -3, 6.02, "", { host::Destination::Kind::Fx, "Hall", hall, 0 } };
        const auto level = [&] { return s.cubase.channel(s.vox).sends[1].level; };
        s.next("{'kind':'send.set','track':'" + s.track("Vox") + "','send':2,'level':'-12 dB'}," + s.curve("'send':2," + std::string(kFade), "send"));
        CHECK(at(level(), -16));
        if (alone) s.hisRow();
        CHECK(clean(s.back("r1", alone)) && at(level(), -3));
        s.next("{'kind':'send.set','track':'" + s.track("Vox") + "','send':2,'level':'-12 dB'}");
        s.next(s.curve("'send':2," + std::string(kFade), "send"));
        CHECK(at(level(), -16) && s.back("r2")["held_back"].items()[0]["state"].str() == "kept" && at(level(), -16));      // the curve moves it
        s.cubase.readOn.clear();                                // ... and now it only stands there
        CHECK(clean(s.back("r2")) && at(level(), -3));

        Fader p;
        const uint64_t lead = p.cubase.addTrack(C::kInstrument, "Lead");
        p.cubase.addInstrument(lead, "Synth", 0.25);
        const std::string of = "'plugin':'" + host::pluginsOf(lead).instrument->id + "','parameter':7,";
        const auto value = [&] { return p.cubase.device(lead)->value; };
        p.next("{'kind':'parameter.set'," + of + "'to':'60'}");
        p.next("{'kind':'automation.write'," + of + "'points':[[2,1,0.4],[6,1,0.8]]}");
        CHECK(at(value(), 0.6) && p.w.windowState() == TaskState::Done);
        p.cubase.cursor = 16;
        p.cubase.turn();
        CHECK(value() > 0.65);
        p.w.desk->goBack(kStudio, "r1");                        // the older one first: not while the curve is there
        p.w.run();
        const Json j = *p.w.desk->backResult("r1");
        CHECK(j["held_back"].items()[0]["why"].str().find("utomation controls this parameter now") != std::string::npos && !j["held_back"].items()[0]["with_consent"].boolOr(true));
        if (alone) p.hisRow();
        CHECK(clean(p.back("r2", alone)) && at(value(), 0.6) && clean(p.back("r1", alone)) && at(value(), 0.25));
        p.next("{'kind':'parameter.set'," + of + "'to':'60'}");
        p.next("{'kind':'automation.write'," + of + "'points':[[2,1,0.4],[6,1,0.8]]}");
        p.cubase.readOn.clear();
        CHECK(value() > 0.65 && clean(p.back("r3")) && at(value(), 0.25));
    }
}

// What moved along with a fader and has a curve of its own since is left to that curve.
void alongWithTheVca()
{
    Fader s;
    const uint64_t two = s.cubase.addTrack(C::kAudio, "Vox 2"), vca = s.cubase.addTrack(C::kVca, "VCA 1");
    s.volume() = 0;
    s.cubase.links.push_back({ 1, { s.vox, two }, vca });
    s.next("{'kind':'mix.set','track':'" + s.track("VCA 1") + "','volume':'-5'}");
    s.next(s.curve());
    CHECK(at(s.volume(), -16) && at(s.cubase.channel(two).volume, -5));
    CHECK(clean(s.back("r1")) && at(s.cubase.channel(vca).volume, 0) && at(s.cubase.channel(two).volume, 0));
    CHECK(at(s.volume(), -16));
}

// Cubase leaves a VCA fader where the curve had it, and it cannot be set alone: that stays, and is said.
void curveOnTheVca()
{
    for (const bool alone : { false, true }) {
        Fader s;
        const uint64_t vca = s.cubase.addTrack(C::kVca, "VCA 1");
        s.cubase.links.push_back({ 1, { s.vox }, vca });
        s.cubase.channel(vca).volume = -4;
        s.next("{'kind':'automation.write','track':'" + s.track("VCA 1") + "','value':'volume','points':[[1,1,-18],[60,1,-18]]}");
        s.cubase.track("VCA 1")->curves[0].before = 102.0 / 132;     // real Cubase: its Undo leaves the fader at the curve's -18
        CHECK(at(s.cubase.channel(vca).volume, -18));
        if (alone) s.hisRow();
        const Json j = s.back("r1", alone);
        CHECK(j["state"].str() == "put_back" && j["held_back"].items().empty() && j["remarks"].items().size() == 1);
        const std::string why = j["remarks"].items().empty() ? "" : j["remarks"].items()[0]["why"].str();
        CHECK(why == "the curve is gone, but the value stands at -18.00 dB instead of -4.00 dB");
        if (why != "the curve is gone, but the value stands at -18.00 dB instead of -4.00 dB") printf("  %s\n", j.dump().c_str());
        CHECK(at(s.cubase.channel(vca).volume, -18));
    }
}

// A curve moves a parameter, and with it the settings of the plug-in as a whole.
void theSettings()
{
    ChainWorld s;
    const std::string mine = ChainWorld::vital("Mine", 33);
    const uint64_t t = s.instrument("Lead", "Vital", mine, "Mine");
    s.run("[{'kind':'sound.set','track':'" + s.track("Lead") + "','sound':'" + s.soundIdOf("Glass") + "'}]");
    s.w.finish();
    s.run("[{'kind':'automation.write','plugin':'" + host::pluginsOf(t).instrument->id + "','parameter':7,'points':[[2,1,0.4],[6,1,0.8]]}]");
    s.w.finish();
    s.cubase.device(t)->state = ChainWorld::vital("Glass", 12);
    s.w.desk->goBack(kStudio, "r1");
    s.w.run();
    const Json j = *s.w.desk->backResult("r1");
    const Json& held = j["held_back"].items()[0];
    CHECK(held["why"].str().find("cannot be told whether they were changed") != std::string::npos && held["state"].str() != "changed_since" && held["with_consent"].boolOr(false));
    s.w.desk->goBack(kStudio, "r1", { true, {} });
    s.w.run();
    CHECK(s.cubase.device(t)->state == mine);
}

// The step that takes the last point: the value from before the curve is set again, or the result says where it stayed.
void lastPointGone()
{
    const std::string all = "'from':[1,1],'to':[9,1]";
    const auto playAt = [](Fader& s) { s.cubase.turn(); };

    Fader s;
    s.next(s.curve());
    playAt(s);
    CHECK(at(s.volume(), -16));
    s.next(s.curve(all));
    CHECK(s.cubase.curve(s.vox, 1)->points.empty() && at(s.volume(), 5.65));
    CHECK(s.step(0)["value_back"].str() == "+5.65 dB" && !s.step(0).has("value_left_at"));
    s.putBack();                                    // the curve is there again and has the value
    CHECK(s.w.windowState() == TaskState::PutBack && !s.cubase.curve(s.vox, 1)->points.empty() && at(s.volume(), -16));

    Fader his;                                      // nobody knows what was there before a curve of his
    his.cubase.track(his.vox)->curves.push_back({ 1, 0, 0, 0, { { 0, (-20 + 120) / 132.0 }, { 8, (-20 + 120) / 132.0 } } });
    his.cubase.readOn.insert("channel " + std::to_string(his.cubase.channelOf(his.vox)));
    playAt(his);
    his.next(his.curve(all));
    CHECK(at(his.volume(), -20) && his.step(0)["value_left_at"].str() == "-20.00 dB" && !his.step(0).has("value_back"));

    for (const char* to : { "'volume':'-3'", "'volume':'-16'" }) {      // a later step says the value, also the one it has
        Fader then;
        then.next(then.curve());
        playAt(then);
        then.cubase.readOn.clear();                 // it stands where the curve is, so a step may set it
        then.next(then.curve(all) + "," + then.set(to));
        CHECK(then.w.windowState() == TaskState::Done && at(then.volume(), std::string(to) == "'volume':'-3'" ? -3 : -16));
    }

    Fader held;                                     // Read on: the refusal says what works
    held.next(held.curve());
    playAt(held);
    CHECK(held.refused("[" + held.curve(all) + "," + held.set() + "]").find("set the value in a second task") != std::string::npos);

    Fader off;                                      // Read off and the value set by hand: nothing to bring back
    off.next(off.curve());
    off.cubase.readOn.clear();
    off.volume() = 2;
    off.next(off.curve(all));
    CHECK(at(off.volume(), 2) && !off.step(0).has("value_back"));

    Fader rests;                                    // Read off, but it stands where the curve is: put back leaves it there again
    rests.next(rests.curve());
    playAt(rests);
    rests.cubase.readOn.clear();
    rests.next(rests.curve(all));
    CHECK(at(rests.volume(), 5.65));
    rests.putBack();
    CHECK(rests.w.windowState() == TaskState::PutBack && at(rests.volume(), -16));
}

} // namespace

void underCurveTests()
{
    lastPointGone();
    valueAndCurve();
    onlyTheCurve();
    theOlderRoundFirst();
    throughTheOldValue();
    hisCurve();
    readOff();
    notAsAtApply();
    inTheOrderOfTheTask();
    sendsAndParameters();
    alongWithTheVca();
    curveOnTheVca();
    theSettings();
}
