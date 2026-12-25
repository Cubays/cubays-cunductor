// automation.change: a curve that is there, all of it or a range of bars, higher or lower.
#include <cmath>

#include "chain_world.h"
#include "cunductor/automation.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using Fake = host::FakeCubase;
constexpr double kTick = 1.0 / 480, kDb = 1.0 / 132;        // of the made-up fader
constexpr uint32_t kCurved = 1;                             // CU_AUTO_POINT_CURVED

bool alike(double a, double b) { return std::fabs(a - b) < 1e-4; }
double normOf(double db) { return (db + 120) / 132; }

struct Desk : ChainWorld {
    uint64_t vox = cubase.addTrack(Fake::kAudio, "Vox"), hall = cubase.addTrack(Fake::kFx, "Hall");
    // A swell, a jump of two points at one place, a bend, and a fade to silence.
    std::vector<Fake::Point> song = { { 0, normOf(-12) }, { 8, normOf(-6) }, { 16, normOf(-6) }, { 16, normOf(-3) }, { 24, normOf(-3), kCurved, 0.8f, 0.2f }, { 32, normOf(-9) }, { 40, 0 } };
    Desk() { cubase.channel(vox).sends[1] = { true, false, -3, 6.02, "", { host::Destination::Kind::Fx, "Hall", hall, 0 } }; }

    void draw(uint64_t on, int kind, std::vector<Fake::Point> points, int send = 0) { cubase.track(on)->curves.push_back({ kind, 0, send, 0, std::move(points) }); }
    std::string change(const std::string& on, const std::string& rest) { return "[" + kindStep("automation.change", "'track':'" + track(on) + "'," + rest) + "]"; }
    std::vector<Fake::Point> points(uint64_t on, int kind) { return cubase.curve(on, kind)->points; }
};

bool are(const std::vector<Fake::Point>& have, const std::vector<Fake::Point>& want)
{
    bool same = have.size() == want.size();
    for (size_t i = 0; same && i < want.size(); ++i)
        same = alike(have[i].at, want[i].at) && alike(have[i].value, want[i].value) && have[i].flags == want[i].flags && (!want[i].flags || (alike(have[i].x, want[i].x) && alike(have[i].y, want[i].y)));
    if (!same)
        for (const auto& p : have) printf("  has %.5f %.5f %u\n", p.at, p.value, p.flags);
    return same;
}

void allOfIt()
{
    for (const int way : { 0, 1 }) {
        Desk s;
        s.draw(s.vox, 1, s.song);
        s.run(s.change("Vox", "'value':'volume','by':2"));
        std::vector<Fake::Point> want = s.song;
        for (Fake::Point& p : want)
            if (p.value > 0) p.value += 2 * kDb;            // silence stays silence
        CHECK(s.w.windowState() == TaskState::Done && are(s.points(s.vox, 1), want) && s.cubase.rows.size() == 1 && s.cubase.readOn.size() == 1);
        const Change& shown = s.w.shown.steps[0];
        CHECK(shown.title == "Volume automation, bars 1 to 100 on Vox" && shown.summary == "-oo to -1.00 dB, 7 points" && shown.effect == Effect::Overwrite);
        const Json step = s.step(0);
        CHECK(!step.has("after") && !step.has("limited") && step["track"].str() == s.track("Vox"));
        CHECK(step["new_curve"]["points"].items()[1].dump() == "[3,1,-4,\"ramp\"]" && step["old_curve"]["points"].items()[1].dump() == "[3,1,-6,\"ramp\"]");
        if (way == 0) s.cubase.undo();                      // his own Undo: one row
        else s.his(), s.putBack();
        CHECK(are(s.points(s.vox, 1), s.song));
    }

    Desk d;                                                 // back down it is what it was, silence too
    d.draw(d.vox, 1, d.song);
    d.run(d.change("Vox", "'value':'volume','by':2"));
    d.w.finish();
    d.run(d.change("Vox", "'value':'volume','by':-2"));
    CHECK(are(d.points(d.vox, 1), d.song));
}

// Inside the range the curve is higher by as much everywhere, outside it is what it was.
void aRange()
{
    for (const std::string range : { "'from':[4,1],'to':[8,1]", "'from':[4,1]", "'to':[8,1]" }) {
        Desk s;
        s.song[4].flags = 0;                                // the made-up Cubase reads a bend as a line
        s.draw(s.vox, 4, s.song, 1);
        const host::CurveTarget t{ host::CurveKind::SendLevel, s.vox, 0, 1 };
        const auto at = [&] {
            std::vector<double> all;
            for (double place = 1.2; place < 60; place += 1.5) all.push_back(*host::curveValue(t, place));
            return all;
        };
        const std::vector<double> before = at();
        s.run(s.change("Vox", "'value':'send','send':2,'by':-3," + range));
        CHECK(s.w.windowState() == TaskState::Done && s.cubase.rows.size() == 1);
        const std::vector<double> after = at();
        const bool open = range.find("to") == std::string::npos, first = range.find("from") == std::string::npos;
        for (size_t i = 0; i < before.size(); ++i) {
            const double place = 1.2 + 1.5 * (double)i;
            const bool in = (first || place > 12) && (open || place < 28);
            if (place > 32 && in) continue;                 // on the way to silence the made-up fader gives another way
            CHECK(alike(after[i], before[i] - (in ? 3 * kDb : 0)));
        }
        s.his();
        s.putBack();
        CHECK(are(s.points(s.vox, 4), s.song));
    }

    Desk b;                                                 // a bend stays one
    b.draw(b.vox, 1, b.song);
    b.run(b.change("Vox", "'value':'volume','by':1,'from':[4,1]"));
    const std::vector<Fake::Point> bent = b.points(b.vox, 1);
    CHECK(std::any_of(bent.begin(), bent.end(), [](const Fake::Point& p) { return alike(p.at, 24) && p.flags == kCurved && alike(p.x, 0.8) && alike(p.y, 0.2) && alike(p.value, normOf(-2)); }));

    Desk e;                                                 // up to the end, and from the start: no point more there
    e.draw(e.vox, 2, { { 4, 0.2 }, { 8, 0.4 }, { 40, 0.4 } });
    e.run(e.change("Vox", "'value':'pan','by':20,'from':[6,1]"));
    CHECK(are(e.points(e.vox, 2), { { 4, 0.2 }, { 8, 0.4 }, { 20 - kTick, 0.4 }, { 20, 0.5 }, { 40, 0.5 } }));
    e.w.finish();
    e.run(e.change("Vox", "'value':'pan','by':20,'to':[2,3]"));
    CHECK(are(e.points(e.vox, 2), { { 4, 0.3 }, { 6, 0.4 }, { 6 + kTick, 0.3 + 0.1 * kTick / 2 }, { 8, 0.4 }, { 20 - kTick, 0.4 }, { 20, 0.5 }, { 40, 0.5 } }));

    Desk c;                                                 // the range has no point of its own
    c.draw(c.vox, 1, { { 0, normOf(-6) }, { 40, normOf(-6) } });
    c.run(c.change("Vox", "'value':'volume','by':1.5,'from':[3,1],'to':[5,1]"));
    CHECK(are(c.points(c.vox, 1), { { 0, normOf(-6) }, { 8 - kTick, normOf(-6) }, { 8, normOf(-4.5) }, { 16, normOf(-4.5) }, { 16 + kTick, normOf(-6) }, { 40, normOf(-6) } }));
}

// Past the end of the scale it is cut off flat, and what is below keeps its way.
void theEndOfTheScale()
{
    Desk s;
    s.draw(s.vox, 1, { { 0, normOf(-6) }, { 24, normOf(6) }, { 32, normOf(-6) }, { 40, normOf(-6) } });
    s.run(s.change("Vox", "'value':'volume','by':9"));      // the made-up fader ends at 12.04 dB, and its way at 12
    CHECK(are(s.points(s.vox, 1), { { 0, normOf(3) }, { 18.08, 1 }, { 24, 1 }, { 25.97333, 1 }, { 32, normOf(3) }, { 40, normOf(3) } }));
    CHECK(s.step(0)["limited"].dump() == "{\"at\":12,\"points\":1,\"first\":[7,1],\"last\":[7,1]}");

    Desk p;
    p.draw(p.vox, 2, { { 0, 0.05 }, { 16, 0.5 }, { 32, 0.1 } });
    p.run(p.change("Vox", "'value':'pan','by':-30"));
    CHECK(p.points(p.vox, 2).size() == 5 && p.points(p.vox, 2)[0].value == 0 && alike(p.points(p.vox, 2)[2].value, 0.35) && p.step(0)["limited"]["points"].intOr(0) == 2 && p.step(0)["limited"]["at"].numberOr(0) == -100);
    p.w.finish();
    CHECK(p.refused(p.change("Vox", "'value':'pan','by':-1,'from':[1,1],'to':[1,2]")).starts_with("no_change"));
}

void everyValue()
{
    Desk s;
    const uint64_t keys = s.cubase.addTrack(Fake::kMidi, "Keys"), bus = s.cubase.addTrack(Fake::kGroup, "Bus");
    s.draw(keys, 1, { { 0, 101.0 / 128 }, { 8, 51.0 / 128 }, { 16, 0 } });
    s.draw(bus, 1, { { 0, normOf(-6) } });
    s.draw(s.hall, 1, { { 0, normOf(-6) } });
    s.draw(s.vox, 2, { { 0, 0.5 }, { 8, 0.6 } });
    s.run("[" + kindStep("automation.change", "'track':'" + s.track("Keys") + "','value':'volume','by':-60") + "," + kindStep("automation.change", "'track':'" + s.track("Bus") + "','value':'volume','by':1") + "," +
          kindStep("automation.change", "'track':'" + s.track("Hall") + "','value':'volume','by':1") + "," + kindStep("automation.change", "'track':'" + s.track("Vox") + "','value':'pan','by':-20") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.rows.size() == 1);
    const std::vector<Fake::Point> volume = s.points(keys, 1);          // 100 falls to 40 and 50 to 0, "off" stays off
    CHECK(volume.size() == 4 && alike(volume[0].value, 41.0 / 128) && alike(volume[1].value, 1.0 / 128) && alike(volume[2].value, 1.0 / 128) && volume[3].value == 0);
    CHECK(are(s.points(bus, 1), { { 0, normOf(-5) } }) && are(s.points(s.hall, 1), { { 0, normOf(-5) } }) && are(s.points(s.vox, 2), { { 0, 0.4 }, { 8, 0.5 } }));

    Desk p;
    const uint64_t synth = p.instrument("Synth", "Vital", p.vital("Init", 60));
    const std::string of = "'plugin':'" + p.pluginIdOf(synth) + "','parameter':7,";
    p.run("[" + kindStep("automation.write", of + "'points':[[1,1,0.2],[5,1,0.6]]") + "]");
    p.w.finish();
    p.run("[" + kindStep("automation.change", of + "'by':0.1") + "]");
    CHECK(p.w.windowState() == TaskState::Done && alike(p.points(synth, 6)[0].value, 0.3) && alike(p.points(synth, 6)[1].value, 0.7) && p.step(0)["plugin"].str() == p.pluginIdOf(synth));

    Desk l;                                                 // of a list it goes from one entry to another
    const uint64_t pad = l.instrument("Pad", "Vital", l.vital("Init", 60));
    l.cubase.device(pad)->params = { { 7, "Shape", "", 0, 4, 1, { "Sine", "Triangle", "Saw", "Square", "Noise" } }, { 8, "Sync", "", 0, 1, 0, { "Off", "On" } } };
    const std::string shape = "'plugin':'" + l.pluginIdOf(pad) + "','parameter':7,";
    l.cubase.track(pad)->curves.push_back({ 6, l.cubase.device(pad)->id, 0, 7, { { 0, 0.25 }, { 8, 0.75 }, { 16, 0 } } });
    l.run("[" + kindStep("automation.change", shape + "'by':0.4") + "]");       // two of the four steps
    CHECK(are(l.points(pad, 6), { { 0, 0.75 }, { 8, 1 }, { 16, 0.5 } }));
    CHECK(l.step(0)["limited"]["points"].intOr(0) == 1 && l.step(0)["limited"]["at"].str() == "Noise");
    l.w.finish();
    CHECK(l.refused("[" + kindStep("automation.change", shape + "'by':0.1") + "]").find("at least 1 divided by 4") != std::string::npos);
    CHECK(l.refused("[" + kindStep("automation.change", "'plugin':'" + l.pluginIdOf(pad) + "','parameter':8,'by':1") + "]").starts_with("bad_step: This value is a switch"));
}

void refusals()
{
    Desk s;
    s.draw(s.vox, 1, s.song);
    s.draw(s.vox, 3, { { 0, 0 }, { 8, 1 } });
    const auto no = [&](const std::string& rest) { return s.refused(s.change("Vox", rest)); };
    CHECK(no("'value':'volume'").starts_with("bad_step") && no("'value':'volume','by':0").starts_with("bad_step") && no("'value':'volume','by':'2 dB'").starts_with("bad_step"));
    CHECK(no("'value':'mute','by':1").starts_with("bad_step"));
    CHECK(no("'value':'pan','by':10").starts_with("no_curve"));
    CHECK(no("'value':'volume','by':1,'from':[5,1],'to':[3,1]").starts_with("bad_step") && no("'value':'volume','by':1,'from':[999,1]").starts_with("bad_point") && no("'value':'volume','by':1,'from':5").starts_with("bad_step"));
    CHECK(no("'value':'volume','by':1,'from':[12,1]").starts_with("no_change"));        // silent there
    const std::string one = kindStep("automation.change", "'track':'" + s.track("Vox") + "','value':'volume','by':1");
    CHECK(s.refused("[" + one + "," + one + "]").starts_with("twice"));
    CHECK(s.refused("[{'kind':'track.create','type':'instrument','name':'Pad','as':'$p'}," + kindStep("automation.change", "'track':'$p','value':'volume','by':1") + "]").starts_with("no_curve"));
}

} // namespace

void curveChangeTests()
{
    allOfIt();
    aRange();
    theEndOfTheScale();
    everyValue();
    refusals();
}
