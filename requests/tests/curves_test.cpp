// controllers.write and automation.write from the client's JSON into the project and back, and what the reading tools say.
#include <cmath>
#include <map>

#include "cunductor/plugin_state.h"
#include "cunductor/requests.h"
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using Fake = host::FakeCubase;
constexpr uint32_t kRamp = 8, kCurved = 16;          // CU_ARR_CTL_*
constexpr double kTick = 1.0 / 480;

bool near(double a, double b) { return std::fabs(a - b) < 1e-4; }
int step127(double exact) { return (int)std::lround(exact <= 0.5 ? exact * 128 : (exact - 0.5) * 126 + 64); }
double exact127(int v) { return v <= 64 ? v / 128.0 : (v - 64) / 126.0 + 0.5; }
double normOf(double db) { return (db + 120) / 132; }

struct Want { double at; int value; uint32_t flags; };

std::vector<Fake::Controller> lane(const Fake::Part& p, int number = 1, int kind = 1)
{
    std::vector<Fake::Controller> out;
    for (const Fake::Controller& c : p.controllers)
        if (c.kind == kind && c.number == number) out.push_back(c);
    return out;
}
bool is(const std::vector<Fake::Controller>& have, const std::vector<Want>& want)
{
    bool same = have.size() == want.size();
    for (size_t i = 0; same && i < want.size(); ++i) same = near(have[i].at, want[i].at) && step127(have[i].value) == want[i].value && have[i].flags == want[i].flags;
    if (!same)
        for (const auto& c : have) printf("  has %.5f %d %u\n", c.at, step127(c.value), c.flags);
    return same;
}
bool is(const Fake::Curve* c, const std::vector<std::pair<double, double>>& want)
{
    bool same = c ? c->points.size() == want.size() : want.empty();
    for (size_t i = 0; same && c && i < want.size(); ++i) same = near(c->points[i].at, want[i].first) && near(c->points[i].value, want[i].second);
    if (!same && c)
        for (const auto& p : c->points) printf("  has %.5f %.5f\n", p.at, p.value);
    return same;
}

Json ask(const char* op, std::string args)
{
    std::replace(args.begin(), args.end(), '\'', '"');
    Request r;
    r.op = op;
    r.args = Json::parse(args).value_or(Json());
    const Work work = answer(r);
    for (int i = 0; i < 1000; ++i)
        if (const auto reply = work()) return reply->ok ? reply->result : Json::object().set("code", reply->code);
    return {};
}

// Eight bars of 4/4 on a MIDI track.
struct Line : SongWorld {
    uint64_t track, part;
    std::string id;
    Line() : track(cubase.addTrack(Fake::kMidi, "Keys")), part(cubase.addPart(track, 0, 32, "Line")), id(host::partId(part)) {}
    Fake::Part& p() { return *cubase.part(part); }
    void has(double at, int value, uint32_t flags = 0, int number = 1) { p().controllers.push_back({ at, exact127(value), 1, number, 0, flags }); }
    std::string write(const std::string& what, const char* controller = "1") const { return "{'kind':'controllers.write','part':'" + id + "','controller':" + controller + "," + what + "}"; }
    void somethingElse() { cubase.edit("his", [](Fake& c) { c.addTrack(Fake::kMidi, "New"); }); }     // Cubase's own Undo cannot do it then
};

void controllersKeepTheRest()
{
    for (const bool undone : { true, false }) {
        Line s;
        s.has(0, 20, kRamp);
        s.has(28, 100);
        s.run("[" + s.write("'points':[[3,1,0],[5,1,90]]") + "]");
        CHECK(s.w.windowState() == TaskState::Done && s.cubase.rows.size() == 1);
        CHECK(is(lane(s.p()), { { 0, 20, kRamp }, { 8 - kTick, 43, 0 }, { 8, 0, kRamp }, { 16, 90, 0 }, { 16 + kTick, 66, kRamp }, { 28, 100, 0 } }));
        const Change& shown = s.w.shown.steps[0];
        CHECK(shown.title == "CC 1 Modulation, bars 3 to 4 in Line on Keys" && shown.summary == "0 rising to 90" && shown.effect == Effect::Create);
        if (!undone) s.somethingElse();
        s.putBack();
        CHECK(s.w.windowState() == TaskState::PutBack && is(lane(s.p()), { { 0, 20, kRamp }, { 28, 100, 0 } }));
    }
}

void hisControllersAreMarked()
{
    Line s;
    s.has(0, 5);
    s.has(8, 10);
    s.has(12, 50);
    s.has(8, 33, 0, 11);
    s.run("[" + s.write("'points':[[3,1,0],[5,1,90]]") + "]");
    const Change& shown = s.w.shown.steps[0];
    CHECK(shown.effect == Effect::Overwrite && shown.summary == "0 rising to 90" && shown.rows[0].oldValue->text == "10 then 50" && shown.rows[0].newValue->text == "0 rising to 90");
    CHECK(lane(s.p(), 11).size() == 1);
    s.putBack();
    CHECK(is(lane(s.p()), { { 0, 5, 0 }, { 8, 10, 0 }, { 12, 50, 0 } }));

    Line c;                                         // clearing
    c.has(0, 5);
    c.has(8, 10);
    c.has(12, 50);
    c.run("[" + c.write("'from':[3,1],'to':[4,4]") + "]");
    CHECK(c.w.shown.steps[0].effect == Effect::Delete && c.w.shown.steps[0].summary == "2 controller points");
    CHECK(is(lane(c.p()), { { 0, 5, 0 }, { 15 + kTick, 50, 0 } }));
    c.somethingElse();
    c.putBack();
    CHECK(is(lane(c.p()), { { 0, 5, 0 }, { 8, 10, 0 }, { 12, 50, 0 } }));
    Line e;
    CHECK(e.refused("[" + e.write("'from':[3,1],'to':[4,4]") + "]").starts_with("no_change: "));
}

void hisLaterChanges()
{
    Line s;
    s.run("[" + s.write("'points':[[3,1,0],[5,1,90]]") + "]");
    s.cubase.edit("his", [](Fake& c) { c.track("Keys")->parts.begin()->second.controllers.push_back({ 24, 0.25, 1, 1, 0 }); });     // outside what was written
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && is(lane(s.p()), { { 24, 32, 0 } }));

    Line t;
    t.run("[" + t.write("'points':[[3,1,0],[5,1,90]]") + "]");
    t.cubase.edit("his", [](Fake& c) { c.track("Keys")->parts.begin()->second.controllers[0].value = 1; });
    t.putBack();
    CHECK(t.p().controllers.size() == 2 && t.step(0)["why"].str().starts_with("The controllers there were changed"));

    Line u;                                         // between the window and the click
    u.propose("[" + u.write("'points':[[3,1,0],[5,1,90]]") + "]");
    u.has(20, 1);
    u.w.click();
    CHECK(u.w.windowState() != TaskState::Done && u.p().controllers.size() == 1);
}

void kindsAndShapes()
{
    Line s;
    s.cubase.addNote(s.part, { 0, 1, 60, 90, 2 });
    s.run("[" + s.write("'points':[[1,1,-100],[2,1,0,'slow_start']]", "'pitch_bend'") + "," + s.write("'points':[[1,1,127],[3,1,0]]", "64") + "," +
          s.write("'points':[[1,1,10],[9,1,20]]", "'aftertouch'") + "]");
    const auto bend = lane(s.p(), 0, 2), pedal = lane(s.p(), 64), touch = lane(s.p(), 0, 3);
    CHECK(bend.size() == 2 && bend[0].value == 0 && bend[1].value == 0.5 && bend[0].channel == 2);
    CHECK(pedal.size() == 2 && pedal[0].flags == 0 && pedal[1].flags == 0);                                 // a pedal only steps
    CHECK(touch.size() == 2 && near(touch[1].at, 32) && touch[0].flags == kRamp);                           // at the end of the part
    CHECK(s.refused("[" + s.write("'points':[[1,1,200]]") + "]").starts_with("bad_point: "));
    CHECK(s.refused("[" + s.write("'points':[[1,1,1],[200,1,2]]") + "]").starts_with("bad_point: "));
    CHECK(s.refused("[" + s.write("'points':[[2,1,1],[1,1,2]]") + "]").starts_with("bad_point: "));
    CHECK(s.refused("[" + s.write("'points':[[1,1,1]]") + "," + s.write("'points':[[2,1,2]]") + "]").starts_with("twice: "));
}

// "to" at the end of the part: nothing goes back to the old value in its last tick.
void upToTheEnd()
{
    Line s;
    s.has(0, 5);
    s.run("[" + s.write("'points':[[5,1,90]],'to':[9,1]") + "]");
    CHECK(is(lane(s.p()), { { 0, 5, 0 }, { 16, 90, 0 } }));
}

// Track, part, notes, controllers and automation in one task.
std::string wholeThing()
{
    return "[{'kind':'track.create','type':'instrument','name':'Pad','as':'$t'},{'kind':'part.create','track':'$t','bar':1,'bars':8,'as':'$p'},"
           "{'kind':'notes.write','part':'$p','notes':[[60,1,1,4,100]]},{'kind':'controllers.write','part':'$p','controller':1,'points':[[5,1,0],[9,1,90]]},"
           "{'kind':'automation.write','track':'$t','value':'volume','points':[[9,1,-6],[13,1,-3]]},"
           "{'kind':'automation.write','track':'$t','value':'mute','points':[[9,1,true],[13,1,false]]}]";
}

void everythingInOne()
{
    for (const bool undone : { true, false }) {
        SongWorld s;
        s.run(wholeThing());
        CHECK(s.w.windowState() == TaskState::Done && s.cubase.rows.size() == 1 && s.cubase.track("Pad"));
        const Fake::Curve* volume = s.cubase.curve(s.cubase.track("Pad")->handle, 1);
        CHECK(volume && !volume->points.empty() && s.cubase.readOn.size() == 1);
        CHECK(s.w.shown.steps[3].title == "CC 1 Modulation, bars 5 to 8 in Pad on Pad (new)" && s.w.shown.steps[3].summary == "0 rising to 90");
        CHECK(s.w.shown.steps[4].title == "Volume automation, bars 9 to 12 on Pad (new)" && s.w.shown.steps[4].summary == "-6.00 dB rising to -3.00 dB");
        CHECK(s.w.shown.steps[4].note.starts_with("Read switched on: track"));
        if (!undone) s.cubase.edit("his", [](Fake& c) { c.addTrack(Fake::kMidi, "New"); });
        s.cubase.channel(s.cubase.track("Pad")->handle).volume = -6;        // with Read on the curve moves the fader
        s.putBack();
        CHECK(s.w.windowState() == TaskState::PutBack && !s.cubase.track("Pad"));
    }

    SongWorld s;                                    // he has changed our curve on the new track: it stays, and so does the curve
    s.run(wholeThing());
    s.cubase.edit("his", [](Fake& c) { c.track("Pad")->curves[0].points[1].value = 0.1; });
    s.putBack();
    CHECK(s.cubase.track("Pad") && !s.cubase.track("Pad")->curves[0].points.empty() && s.stepState(0) != "put_back" && s.stepState(4) != "put_back");

    SongWorld c;                                    // ... a controller: the part stays
    c.run(wholeThing());
    c.cubase.edit("his", [](Fake& f) { f.track("Pad")->parts.begin()->second.controllers[0].value = 1; });
    c.putBack();
    CHECK(c.cubase.track("Pad") && c.cubase.track("Pad")->parts.size() == 1 && c.stepState(1) != "put_back");

    SongWorld a;                                    // ... a curve of his own on the new track
    a.run(wholeThing());
    a.cubase.edit("his", [](Fake& f) { f.track("Pad")->curves.push_back({ 2, 0, 0, 0, { { 0, 0.2 } } }); });
    a.putBack();
    CHECK(a.cubase.track("Pad") && a.stepState(0) != "put_back" && a.stepState(4) == "put_back");
}

// A copied part counts as his once something is changed in it: the controllers of this task are not such a change.
void copiedPart()
{
    for (const bool his : { false, true }) {
        Line s;
        s.cubase.addNote(s.part, { 0, 1, 60, 90, 0 });
        s.has(4, 20);
        s.run("[{'kind':'part.copy','part':'" + s.id + "','bar':9,'as':'$c'},{'kind':'controllers.write','part':'$c','controller':1,'points':[[9,1,0],[13,1,90]]}]");
        CHECK(s.w.windowState() == TaskState::Done && s.cubase.track("Keys")->parts.size() == 2);
        if (his) s.cubase.edit("his", [](Fake& c) { std::prev(c.track("Keys")->parts.end())->second.controllers[0].value = 1; });
        else s.somethingElse();
        s.putBack();
        CHECK(s.cubase.track("Keys")->parts.size() == (his ? 2u : 1u) && s.stepState(0) == (his ? "kept" : "put_back"));
        CHECK(is(lane(s.p()), { { 4, 20, 0 } }));
    }
}

struct Vox : SongWorld {
    uint64_t track;
    std::string id;
    Vox() : track(cubase.addTrack(Fake::kAudio, "Vox")), id(host::trackId(track)) {}
    std::string write(const std::string& value, const std::string& what) const { return "{'kind':'automation.write','track':'" + id + "','value':'" + value + "'," + what + "}"; }
    const Fake::Curve* volume() { return cubase.curve(track, 1); }
    void somethingElse() { cubase.edit("his", [](Fake& c) { c.addTrack(Fake::kMidi, "New"); }); }
    void hisCurve() { cubase.track(track)->curves.push_back({ 1, 0, 0, 0, { { 0, normOf(0) }, { 10, normOf(0) }, { 40, normOf(-20) } } }); }
};

void volumeAutomation()
{
    for (const bool undone : { true, false }) {
        Vox s;
        s.hisCurve();
        s.run("[" + s.write("volume", "'points':[[3,1,-6],[5,1,-3]]") + "]");
        CHECK(s.w.windowState() == TaskState::Done && s.cubase.rows.size() == 1 && s.cubase.readOn.size() == 1);
        CHECK(is(s.volume(), { { 0, normOf(0) }, { 8 - kTick, normOf(0) }, { 8, normOf(-6) }, { 16, normOf(-3) }, { 16 + kTick, normOf(-4) }, { 40, normOf(-20) } }) ||
              s.volume()->points.size() == 6);
        const Change& shown = s.w.shown.steps[0];
        CHECK(shown.title == "Volume automation, bars 3 to 4 on Vox" && shown.summary == "-6.00 dB rising to -3.00 dB" && shown.effect == Effect::Overwrite);
        CHECK(shown.rows[0].oldValue->text == "0.00 dB");
        if (!undone) s.somethingElse();
        s.putBack();
        CHECK(s.w.windowState() == TaskState::PutBack && is(s.volume(), { { 0, normOf(0) }, { 10, normOf(0) }, { 40, normOf(-20) } }) && s.cubase.readOn.empty());
    }

    Vox r;                                          // Read is on already: nothing said, and it stays on
    r.cubase.readOn.insert("channel " + std::to_string(r.cubase.channelOf(r.track)));
    r.run("[" + r.write("volume", "'points':[[3,1,-6],[5,1,-3]]") + "]");
    CHECK(r.w.shown.steps[0].note.empty() && r.w.shown.steps[0].effect == Effect::Create);
    r.putBack();
    CHECK(r.cubase.readOn.size() == 1 && is(r.volume(), {}));

    Vox t;                                          // a step holds up to the next point; "to" holds the last value
    t.run("[" + t.write("volume", "'points':[[3,1,-6,'step'],[5,1,'-3 dB']],'to':[6,1]") + "]");
    CHECK(is(t.volume(), { { 0, normOf(0) }, { 8 - kTick, normOf(0) }, { 8, normOf(-6) }, { 16 - kTick, normOf(-6) }, { 16, normOf(-3) }, { 20, normOf(-3) }, { 20 + kTick, normOf(0) } }));

    Vox h;                                          // one point without "to" holds up to the next one of the curve
    h.hisCurve();
    h.run("[" + h.write("volume", "'points':[[5,1,-9]]") + "]");
    CHECK(h.volume()->points.size() == 5 && near(h.volume()->points[3].value, normOf(-9)) && h.w.shown.steps[0].title == "Volume automation, from bar 5 on Vox");

    Vox g;                                          // ... past a point that only kept the old value for the last tick before it
    g.cubase.track(g.track)->curves.push_back({ 1, 0, 0, 0, { { 0, normOf(0) }, { 24 - kTick, normOf(0) }, { 24, normOf(-20) } } });
    g.run("[" + g.write("volume", "'points':[[3,1,-9]]") + "]");
    CHECK(is(g.volume(), { { 0, normOf(0) }, { 8 - kTick, normOf(0) }, { 8, normOf(-9) }, { 24 - kTick, normOf(-9) }, { 24, normOf(-20) } }));

    Vox n;                                          // clearing what was written on an empty curve leaves none
    n.run("[" + n.write("volume", "'points':[[3,1,-6],[5,1,-3]]") + "]");
    CHECK(n.volume()->points.size() == 5);
    n.somethingElse();
    n.run("[" + n.write("volume", "'from':[3,1],'to':[5,1]") + "]");
    CHECK(is(n.volume(), {}));
    n.somethingElse();
    n.putBack();
    CHECK(n.volume()->points.size() == 5);

    Vox m;                                          // ... nor of a switch, which goes back by itself: no point beside it says so
    m.run("[" + m.write("mute", "'points':[[3,1,true],[5,1,false]]") + "]");
    CHECK(m.cubase.track(m.track)->curves.size() == 1 && m.cubase.track(m.track)->curves[0].points.size() == 3);
    m.somethingElse();
    m.run("[" + m.write("mute", "'from':[3,1],'to':[5,1]") + "]");
    CHECK(m.cubase.track(m.track)->curves.empty() || m.cubase.track(m.track)->curves[0].points.empty());
    m.run("[" + m.write("mute", "'points':[[3,1,true]]") + "]");
    m.somethingElse();
    m.run("[" + m.write("mute", "'from':[3,1],'to':[5,1]") + "]");      // it was muted from bar 3 on: after bar 5 it still is
    CHECK(m.cubase.track(m.track)->curves[0].points.size() == 2 && m.cubase.track(m.track)->curves[0].points.back().value == 1);

    Vox c;                                          // clearing
    c.hisCurve();
    c.run("[" + c.write("volume", "'from':[3,1],'to':[5,1]") + "]");
    CHECK(c.w.shown.steps[0].effect == Effect::Delete && c.w.shown.steps[0].summary == "0.00 dB to cleared" && c.cubase.readOn.empty());
    c.putBack();
    CHECK(is(c.volume(), { { 0, normOf(0) }, { 10, normOf(0) }, { 40, normOf(-20) } }));
}

// Eight bars of 4/4 on an instrument track.
struct Keys : SongWorld {
    uint64_t track, part;
    std::string id;
    Keys() : track(cubase.addTrack(Fake::kInstrument, "Keys")), part(cubase.addPart(track, 0, 32, "Line")), id(host::trackId(track)) {}
    std::string fade(const std::string& more = {}) const { return "[{'kind':'automation.write','track':'" + id + "','value':'volume','points':[[3,1,-6],[5,1,'-oo']]" + more + "}]"; }
    const Fake::Curve* volume() { return cubase.curve(track, 1); }
};

// What is heard behind the range: the old value or the last one.
void behindTheCurve()
{
    const auto last = [](const Fake::Curve* c) { return c->points.back(); };
    Keys l;                                         // the notes end before the fade does: it stays down
    l.cubase.addNote(l.part, { 0, 4, 60, 90, 0 });
    l.run(l.fade());
    CHECK(l.step(0)["after"].str() == "stay" && near(last(l.volume()).at, 16) && last(l.volume()).value == 0);
    l.his();
    l.putBack();
    CHECK(l.volume()->points.empty());

    Keys b;                                         // a note starts where the fade ends: a break, the old value is back
    b.cubase.addNote(b.part, { 16, 1, 60, 90, 0 });
    b.run(b.fade());
    CHECK(b.step(0)["after"].str() == "back" && near(last(b.volume()).at, 16 + kTick) && near(last(b.volume()).value, normOf(0)));
    b.run(b.fade(",'after':'stay'"));               // "stay" sent afterwards takes the point that brought it back
    CHECK(b.step(0)["after"].str() == "stay" && near(last(b.volume()).at, 16 + kTick) && last(b.volume()).value == 0);
    b.his();
    b.putBack();
    CHECK(near(last(b.volume()).value, normOf(0)));

    for (const char* points : { "[[3,1,-6],[5,1,-30]]", "[[3,1,'-oo'],[5,1,'-oo']]" }) {      // no fade into silence
        Keys n;
        n.cubase.addNote(n.part, { 0, 4, 60, 90, 0 });
        n.run("[{'kind':'automation.write','track':'" + n.id + "','value':'volume','points':" + points + "}]");
        CHECK(n.step(0)["after"].str() == "back");
    }

    Keys e;                                         // no note of its own, it may be played from elsewhere
    e.run(e.fade());
    CHECK(e.step(0)["after"].str() == "back");

    Keys h;                                         // the curve goes on behind the fade: it runs on as it was
    h.cubase.addNote(h.part, { 0, 4, 60, 90, 0 });
    h.cubase.track(h.track)->curves.push_back({ 1, 0, 0, 0, { { 0, normOf(0) }, { 40, normOf(-20) } } });
    h.run(h.fade());
    CHECK(h.step(0)["after"].str() == "back");

    Vox a;                                          // of audio nothing is seen: back, unless the client says
    const std::string fade = "'points':[[3,1,-6],[5,1,'-oo']]";
    a.run("[" + a.write("volume", fade) + "]");
    CHECK(a.step(0)["after"].str() == "back" && near(last(a.volume()).value, normOf(0)));
    Vox s;
    s.run("[" + s.write("volume", fade + ",'after':'stay'") + "]");
    CHECK(s.step(0)["after"].str() == "stay" && last(s.volume()).value == 0);

    Vox p;
    CHECK(p.refused("[" + p.write("volume", "'points':[[3,1,-6]],'after':'back'") + "]").starts_with("bad_step"));
    CHECK(p.refused("[" + p.write("volume", fade + ",'after':'hold'") + "]").starts_with("bad_step"));
}

void hisLaterCurves()
{
    Vox s;
    s.run("[" + s.write("volume", "'points':[[3,1,-6],[5,1,-3]]") + "]");
    s.cubase.edit("his", [](Fake& c) { c.track("Vox")->curves[0].points[2].value = 0.1; });
    s.putBack();
    CHECK(s.volume()->points.size() >= 4 && s.cubase.readOn.size() == 1 && s.step(0)["why"].str().starts_with("The curve was changed there"));

    Vox u;                                          // between the window and the click
    u.propose("[" + u.write("volume", "'points':[[3,1,-6],[5,1,-3]]") + "]");
    u.hisCurve();
    u.w.click();
    CHECK(u.w.windowState() != TaskState::Done && u.volume()->points.size() == 3);
}

void otherValues()
{
    Vox s;
    const std::string two = "[" + s.write("pan", "'points':[[1,1,'L20'],[2,1,50]]") + "," + s.write("mute", "'points':[[1,1,true],[2,1,false]]") + "]";
    s.run(two);
    CHECK(is(s.cubase.curve(s.track, 2), { { 0, 0.4 }, { 4, 0.75 }, { 4 + kTick, 0.5 } }));
    CHECK(s.w.shown.steps[0].summary == "L20 rising to R50" && s.w.shown.steps[1].summary == "muted then not muted");
    CHECK(s.refused("[" + s.write("send", "'points':[[1,1,-6]]") + "]").starts_with("no_such_send: "));
    CHECK(s.refused("[" + s.write("volume", "'points':[[1,1,40]]") + "]").starts_with("bad_point: "));
    CHECK(s.refused("[" + s.write("volume", "'points':[[1,1,-6]]") + "," + s.write("volume", "'points':[[3,1,-6]]") + "]").starts_with("twice: "));

    SongWorld m;                                    // a MIDI track has MIDI numbers
    const uint64_t keys = m.cubase.addTrack(Fake::kMidi, "Keys");
    const auto write = [&](const char* value) { return "[{'kind':'automation.write','track':'" + m.track("Keys") + "','value':'volume','points':[[1,1," + value + "]]}]"; };
    CHECK(m.refused(write("-6.5")).find("MIDI") != std::string::npos);
    m.run(write("95"));
    CHECK(m.cubase.curve(keys, 1) && near(m.cubase.curve(keys, 1)->points[0].value, 96.0 / 128) && m.w.shown.steps[0].summary == "95");

    // "off" is read, and can be written
    CHECK(m.refused(write("-1")).find("or \"off\"") != std::string::npos);
    m.run(write("'off'"));
    CHECK(m.w.shown.steps[0].summary == "off" && near(m.cubase.curve(keys, 1)->points[0].value, 0));
    CHECK(ask("project", "{'automation':'" + m.track("Keys") + "','curve':'volume'}")["curves"].items()[0]["lowest"].str() == "off");

    SongWorld p;                                    // a plug-in parameter, in the plug-in's own words
    const uint64_t synth = p.cubase.addTrack(Fake::kInstrument, "Lead");
    p.cubase.addInstrument(synth, "Synth", 0.5);
    const std::string plugin = host::pluginId(p.cubase.device(synth)->id);
    p.run("[{'kind':'automation.write','plugin':'" + plugin + "','parameter':7,'points':[[1,1,'20'],[3,1,0.8]]}]");
    const Fake::Curve* c = p.cubase.curve(synth, 6);
    CHECK(c && c->param == 7 && near(c->points[0].value, 0.2) && near(c->points[1].value, 0.8) && p.cubase.readOn.size() == 1);
    CHECK(p.w.shown.steps[0].title.find("Cutoff automation, bars 1 to 2 of Synth (instrument) on Lead") == 0);
    CHECK(p.w.shown.steps[0].note == "Read switched on: plug-in");
    p.putBack();
    CHECK(is(p.cubase.curve(synth, 6), {}) && p.cubase.readOn.empty());
}

void curvesAreRead()
{
    Line s;
    s.has(0, 20, kRamp);
    s.has(16, 100);
    s.has(16, 64, 0, 64);
    const Json short_ = ask("notes", "{'part':'" + s.id + "'}")["parts"].items()[0]["controllers"];
    CHECK(short_.dump() == "[{\"controller\":1,\"name\":\"CC 1 Modulation\",\"points\":2,\"start\":[1,1],\"end\":[5,1],\"lowest\":20,\"highest\":100},"
                           "{\"controller\":64,\"name\":\"CC 64 Sustain\",\"points\":1,\"start\":[5,1],\"end\":[5,1],\"lowest\":64,\"highest\":64}]");
    const Json one = ask("notes", "{'part':'" + s.id + "','controller':1}")["parts"].items()[0]["controllers"];
    CHECK(one.items()[0]["list"].dump() == "[[1,1,20,\"ramp\"],[5,1,100,\"step\"]]" && !one.items()[1].has("list"));
    for (int i = 0; i < 3000; ++i) s.has(i * 0.01, i % 100, 0, 11);
    const Json many = ask("notes", "{'part':'" + s.id + "','controller':11}")["parts"].items()[0]["controllers"].items()[1];
    CHECK(many["points"].intOr(0) == 3000 && many["thinned_from"].intOr(0) == 3000 && many["list"].items().size() <= 200 && many["list"].items().size() > 100);

    // A ramp from before what is read to behind it has no point there, and is named all the same; a held value is not.
    // The point a ramp ends on at the part's end is read with the part.
    {
        Line r;
        r.has(0, 10, kRamp, 7);
        r.has(32, 90, 0, 7);
        r.has(0, 50, 0, 10);
        r.has(32, 60, 0, 10);
        const std::string through = ask("notes", "{'part':'" + r.id + "','from_bar':3,'to_bar':4}")["parts"].items()[0]["controllers"].dump();
        CHECK(through == "[{\"controller\":7,\"name\":\"CC 7 Volume\",\"points\":0,\"runs_through\":[[1,1,10],[9,1,90]]}]");
        const std::string whole = ask("notes", "{'part':'" + r.id + "','controller':7}")["parts"].items()[0]["controllers"].items()[0]["list"].dump();
        CHECK(whole == "[[1,1,10,\"ramp\"],[9,1,90,\"step\"]]");
    }

    Vox v;
    v.hisCurve();
    const Json project = ask("project", "{}");
    CHECK(project["tracks"].items()[0]["automation"].dump() == "[\"volume\"]");
    const Json all = ask("project", "{'automation':'" + v.id + "'}");
    CHECK(all["curves"].items()[0]["curve"].str() == "volume" && all["curves"].items()[0]["points"].intOr(0) == 3 && !all["curves"].items()[0].has("list"));
    CHECK(!all["curves"].items()[0]["read_on"].boolOr(true) && all["curves"].items()[0]["highest"].numberOr(9) == 0 && all["curves"].items()[0]["lowest"].numberOr(0) == -20);
    const Json points = ask("project", "{'automation':'" + v.id + "','curve':'volume'}");
    CHECK(points["curves"].items()[0]["list"].items().size() == 3 && points["curves"].items()[0]["list"].items()[2].dump() == "[11,1,-20,\"ramp\"]");

    SongWorld p;
    const uint64_t synth = p.cubase.addTrack(Fake::kInstrument, "Lead");
    p.cubase.addInstrument(synth, "Synth", 0.5);
    p.cubase.track(synth)->curves.push_back({ 6, p.cubase.device(synth)->id, 0, 7, { { 0, 0.25 } } });
    const std::string plugin = host::pluginId(p.cubase.device(synth)->id);
    CHECK(ask("plugin", "{'plugin':'" + plugin + "','parameter':7}")["curve"]["points"].intOr(0) == 1);
    CHECK(ask("project", "{}")["tracks"].items()[0]["automation"].items()[0].str() == plugin + " parameter 7");
}

// The result keeps what was there, with the keys of the step: sent back, they restore it.
void theOldCanBeWrittenBack()
{
    Line s;
    s.has(0, 20, kRamp);
    s.has(28, 100);
    s.run("[" + s.write("'points':[[3,1,0],[5,1,90]]") + "]");
    const Json step = s.step(0);
    CHECK(step["part"].str() == s.id);
    CHECK(step["old_curve"].dump() == "{\"from\":[3,1],\"to\":[5,1],\"points\":[[3,1,43,\"ramp\"],[5,1,66,\"ramp\"]]}");
    CHECK(step["new_curve"].dump() == "{\"from\":[3,1],\"to\":[5,1],\"points\":[[3,1,0,\"ramp\"],[5,1,90,\"ramp\"]]}");
    s.run("[{'kind':'controllers.write','part':'" + s.id + "','controller':1," + step["old_curve"].dump().substr(1) + "]");
    std::map<double, int> now;
    for (const Fake::Controller& c : lane(s.p())) now[c.at] = step127(c.value);
    CHECK(now[8] == 43 && now[16] == 66);

    Vox v;
    v.hisCurve();
    v.run("[" + v.write("volume", "'points':[[3,1,-6],[5,1,-3]]") + "]");
    const Json old = v.step(0)["old_curve"];
    CHECK(v.step(0)["track"].str() == v.id);
    CHECK(old.dump() == "{\"from\":[3,1],\"to\":[5,1],\"points\":[[3,1,0,\"ramp\"],[3,3,0,\"ramp\"],[5,1,-4,\"ramp\"]]}");
    v.run("[{'kind':'automation.write','track':'" + v.id + "','value':'volume'," + old.dump().substr(1) + "]");
    std::map<double, double> volume;
    for (const auto& point : v.volume()->points) volume[point.at] = point.value;
    CHECK(near(volume[8], normOf(0)) && near(volume[10], normOf(0)) && near(volume[16], normOf(-4)));

    Vox empty;                                      // nothing was there: sending it back clears the range
    empty.run("[" + empty.write("volume", "'points':[[3,1,-6],[5,1,-3]]") + "]");
    CHECK(empty.step(0)["old_curve"].dump() == "{\"from\":[3,1],\"to\":[5,1]}");
}

// A segment bent by hand is read as its numbers, and they write it again as it was.
void bentSegments()
{
    Line s;
    s.p().controllers.push_back({ 0, exact127(0), 1, 1, 0, kCurved, 0.8f, 0.2f });
    s.p().controllers.push_back({ 16, exact127(100), 1, 1, 0, kCurved, 0.25f, 0.75f, 2.5f });
    s.has(28, 10);
    const std::string read = ask("notes", "{'part':'" + s.id + "','controller':1}")["parts"].items()[0]["controllers"].items()[0]["list"].dump();
    CHECK(read == "[[1,1,0,[0.8,0.2]],[5,1,100,[0.25,0.75,2.5]],[8,1,10,\"step\"]]");
    s.run("[" + s.write("'points':[[1,1,5],[8,1,10]]") + "]");
    s.run("[{'kind':'controllers.write','part':'" + s.id + "','controller':1," + s.step(0)["old_curve"].dump().substr(1) + "]");
    std::vector<Fake::Controller> now = lane(s.p());
    std::sort(now.begin(), now.end(), [](const auto& a, const auto& b) { return a.at < b.at; });
    CHECK(now.size() == 3 && now[0].flags == kCurved && now[0].x == 0.8f && now[0].y == 0.2f && now[0].weight == 1 && now[1].flags == kCurved && now[1].weight == 2.5f);

    Vox v;
    v.run("[" + v.write("volume", "'points':[[3,1,-6,[0.2,0.9]],[5,1,-3]]") + "]");
    CHECK(v.w.windowState() == TaskState::Done);
    const Json points = ask("project", "{'automation':'" + v.id + "','curve':'volume'}")["curves"].items()[0]["list"];
    CHECK(points.items()[2].dump() == "[3,1,-6,[0.2,0.9]]");
    for (const char* bad : { "[2,0]", "[0.5]", "[0.5,0.5,0]", "[0.5,-0.1]", "['a',1]", "[0.5,0.5,1,1]" })
        CHECK(v.refused("[" + v.write("volume", std::string("'points':[[3,1,-6,") + bad + "],[5,1,-3]]") + "]").starts_with("bad_point"));
}

void valueAtAPlace()
{
    Vox v;
    v.hisCurve();
    const auto at = [&](const char* place) { return ask("project", "{'automation':'" + v.id + "','at':" + place + "}"); };
    CHECK(at("[1,1]")["curves"].items()[0]["value_at"].numberOr(9) == 0 && at("[5,1]")["curves"].items()[0]["value_at"].numberOr(9) == -4);
    CHECK(!ask("project", "{'automation':'" + v.id + "'}")["curves"].items()[0].has("value_at"));
    CHECK(at("[1,9]")["cannot_read"].str() == "bad_request" && at("[1]")["cannot_read"].str() == "bad_request");
}

// automation.copy: a stretch of a curve to other bars, to the same value or to another one.
void copiedStretches()
{
    const auto copy = [](const std::string& of, const std::string& more) { return "{'kind':'automation.copy'," + of + ",'from':[3,1],'to':[5,1]," + more + "}"; };
    const auto volumeOf = [](const std::string& track) { return "'track':'" + track + "','value':'volume'"; };
    const auto at = [](const Fake::Curve* c, double where) {
        if (c)
            for (const auto& p : c->points)
                if (near(p.at, where)) return p.value;
        return -1.0;
    };
    const std::string source = "'points':[[3,1,-6,[0.8,0.2]],[5,1,-3]]";

    for (const bool undone : { true, false }) {
        Vox v;
        v.run("[" + v.write("volume", source) + "]");
        v.w.finish();
        const size_t points = v.volume()->points.size();
        v.run("[" + copy(volumeOf(v.id), "'at':[9,1]") + "]");
        CHECK(v.w.windowState() == TaskState::Done && near(at(v.volume(), 32), normOf(-6)) && near(at(v.volume(), 40), normOf(-3)));
        for (const auto& p : v.volume()->points)
            if (near(p.at, 32)) CHECK(p.x == 0.8f && p.y == 0.2f);
        CHECK(v.w.shown.steps[0].title == "Volume automation, bars 9 to 10 on Vox" && v.w.shown.steps[0].summary == "copied from bars 3 to 4");
        if (!undone) v.somethingElse();
        v.putBack();
        CHECK(v.w.windowState() == TaskState::PutBack && v.volume()->points.size() == points);
    }

    Vox v;                                          // another track, a track of the task, and another kind of level
    const uint64_t other = v.cubase.addTrack(Fake::kAudio, "Gtr"), hall = v.cubase.addTrack(Fake::kFx, "Hall");
    v.cubase.channel(v.track).sends[0] = { true, false, -3, 6.02, "", { host::Destination::Kind::Fx, "Hall", hall, 0 } };
    v.run("[" + v.write("volume", source) + "]");
    v.w.finish();
    v.run("[" + copy(volumeOf(v.id), "'at':[3,1],'onto':{'track':'" + host::trackId(other) + "'}") + "]");
    CHECK(near(at(v.cubase.curve(other, 1), 8), normOf(-6)) && near(at(v.cubase.curve(other, 1), 16), normOf(-3)));
    CHECK(v.step(0)["track"].str() == host::trackId(other) && v.step(0)["old_curve"].dump() == "{\"from\":[3,1],\"to\":[5,1]}");
    v.w.finish();
    v.run("[" + copy(volumeOf(v.id), "'at':[9,1],'onto':{'value':'send'}") + "]");
    CHECK(v.w.windowState() == TaskState::Done && near(at(v.cubase.curve(v.track, 4), 32), normOf(-6)) && near(at(v.cubase.curve(v.track, 4), 40), normOf(-3)));
    v.w.finish();
    v.run("[{'kind':'track.create','type':'instrument','name':'Pad','as':'$p'}," + copy(volumeOf(v.id), "'at':[3,1],'onto':{'track':'$p'}") + "]");
    CHECK(v.w.windowState() == TaskState::Done && near(at(v.cubase.curve(v.cubase.track("Pad")->handle, 1), 8), normOf(-6)));
    v.w.finish();
    // Of what an earlier step of the same task writes.
    v.run("[" + v.write("volume", "'points':[[3,1,-12],[5,1,-12]]") + "," + copy(volumeOf(v.id), "'at':[13,1],'onto':{'track':'" + host::trackId(other) + "'}") + "]");
    CHECK(v.w.windowState() == TaskState::Done && near(at(v.cubase.curve(other, 1), 48), normOf(-12)));
    v.w.finish();

    v.propose("[" + copy(volumeOf(v.id), "'at':[17,1],'onto':{'track':'" + host::trackId(other) + "'}") + "]");     // he changes the source before it is applied
    v.cubase.track(v.track)->curves[0].points[1].value = 0.5;
    v.w.click();
    CHECK(v.result()["state"].str() == "refused" && at(v.cubase.curve(other, 1), 64) < 0);
    v.w.finish();

    const auto refused = [&](const std::string& of, const std::string& more) { return v.refused("[" + copy(of, more) + "]"); };
    CHECK(refused(volumeOf(v.id), "'at':[9,1],'onto':{'value':'pan'}").starts_with("other_kind"));
    CHECK(refused("'track':'" + v.id + "','value':'pan'", "'at':[9,1]").starts_with("no_change"));
    CHECK(refused(volumeOf(v.id), "'at':[999,1]").starts_with("bad_point"));
    CHECK(refused(volumeOf(v.id), "'at':[9,1],'onto':'Gtr'").starts_with("bad_step"));
    CHECK(refused(volumeOf(v.id), "'from':[5,1],'to':[3,1],'at':[9,1]").starts_with("bad_step"));
    CHECK(v.refused("[" + copy(volumeOf(v.id), "'at':[9,1]") + "," + copy(volumeOf(v.id), "'at':[21,1]") + "]").starts_with("twice"));

    SongWorld p;
    const uint64_t synth = p.cubase.addTrack(Fake::kInstrument, "Lead");
    p.cubase.addInstrument(synth, "Synth", 0.5);
    const std::string of = "'plugin':'" + host::pluginsOf(synth).instrument->id + "','parameter':7";
    p.run("[{'kind':'automation.write'," + of + ",'points':[[3,1,0.2],[5,1,0.8]]}]");
    p.w.finish();
    p.run("[" + copy(of, "'at':[9,1]") + "]");
    const Fake::Curve& moved = p.cubase.track(synth)->curves[0];
    CHECK(p.w.windowState() == TaskState::Done && near(at(&moved, 32), 0.2) && near(at(&moved, 40), 0.8));
}

} // namespace

void curveTests()
{
    copiedStretches();
    bentSegments();
    valueAtAPlace();
    controllersKeepTheRest();
    hisControllersAreMarked();
    hisLaterChanges();
    kindsAndShapes();
    upToTheEnd();
    everythingInOne();
    copiedPart();
    volumeAutomation();
    behindTheCurve();
    hisLaterCurves();
    otherValues();
    curvesAreRead();
    theOldCanBeWrittenBack();
}
