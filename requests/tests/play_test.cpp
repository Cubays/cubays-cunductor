// "play": what is played, what he gets back after a range, and what is set for itself.
#include <algorithm>

#include "check.h"
#include "cunductor/fake_cubase.h"
#include "cunductor/host.h"
#include "list.h"
#include "playback.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

// The request over the made-up Cubase, its clock turned by the test. 120 BPM in 4/4: bar 9 begins at 32, two quarters a second.
struct Player {
    host::FakeCubase cubase;
    int64_t now = 1000;

    Player()
    {
        usePlayback({ [](int) {}, [this] { return now; } });
        cubase.cursor = 5;
        cubase.left = 0;
        cubase.right = 16;
    }
    ~Player() { dropPlayback(); }

    Json ask(const std::string& args)
    {
        std::string text = args;
        std::replace(text.begin(), text.end(), '\'', '"');
        Request r;
        r.op = "play";
        r.args = *Json::parse(text);
        Work work = play(r);
        for (int i = 0; i < 300; ++i) {
            if (const std::optional<Reply> reply = work()) return reply->result;
            now += 30;
            cubase.turn();
        }
        return Json::object().set("did", "never");
    }
    std::string did(const std::string& args) { return ask(args)["did"].str(); }
    // So long: the cursor goes on while it plays, round where a cycle is on.
    void wait(int ms)
    {
        for (int t = 0; t < ms; t += 30) {
            now += 30;
            if (cubase.playing) cubase.cursor += 0.06;
            if (cubase.playing && cubase.cycle && cubase.right > cubase.left && cubase.cursor >= cubase.right && cubase.cursor < cubase.right + 0.1) cubase.cursor = cubase.left;
            playback().tick();
        }
    }
    bool asBefore() const { return cubase.cursor == 5 && cubase.left == 0 && cubase.right == 16; }
};

constexpr char kOnce[] = "{'action':'play','from_bar':9,'to_bar':10}";
constexpr char kCycle[] = "{'action':'play','from_bar':9,'to_bar':10,'cycle':true}";
constexpr char kStop[] = "{'action':'stop'}";

} // namespace

void playTests()
{
    {
        Player p;                       // from a bar, without an end: nothing is given back
        const Json r = p.ask("{'action':'play','from_bar':9}");
        CHECK(r["did"].str() == "playing" && r["playing"].boolOr(false) && r["was_playing"].isNull() && r["cursor"].dump() == "[9,1]");
        p.wait(2000);
        CHECK(p.did(kStop) == "stopped" && !p.cubase.playing && p.cubase.cursor > 35);
    }
    {
        Player p;                       // once: it stops at the end, and all is as before
        p.cubase.cycle = true;
        const Json r = p.ask(kOnce);
        CHECK(r["did"].str() == "range" && p.cubase.playing && !p.cubase.cycle && p.cubase.cursor == 32 && p.cubase.left == 0 && p.cubase.right == 16);
        p.wait(3800);
        CHECK(p.cubase.playing);
        p.wait(1000);
        CHECK(!p.cubase.playing && p.cubase.cycle && p.asBefore());
    }
    {
        Player p;                       // as a cycle, until it is stopped
        const Json r = p.ask(kCycle);
        CHECK(r["did"].str() == "cycle" && p.cubase.cycle && p.cubase.left == 32 && p.cubase.right == 40);
        p.wait(9000);
        CHECK(p.cubase.playing && p.cubase.left == 32);
        CHECK(p.did(kStop) == "stopped" && !p.cubase.playing && !p.cubase.cycle && p.asBefore());
    }
    {
        Player p;                       // stopped in Cubase: the same
        p.ask(kCycle);
        p.wait(1000);
        p.cubase.playing = false;
        p.wait(1000);
        CHECK(!p.cubase.cycle && p.asBefore());
    }
    {
        Player p;                       // he goes somewhere else while it plays: the cursor is his, and it plays on
        p.ask(kOnce);
        p.wait(500);
        p.cubase.cursor = 80;
        p.wait(6000);
        CHECK(p.cubase.playing && p.cubase.cursor > 80 && p.cubase.left == 0);
        CHECK(p.did(kStop) == "stopped" && p.cubase.cursor > 80);
    }
    {
        Player p;                       // locators and cycle that he has changed stay
        p.ask(kCycle);
        p.cubase.left = 8;
        p.cubase.right = 48;
        p.did(kStop);
        CHECK(p.cubase.left == 8 && p.cubase.right == 48 && !p.cubase.cycle && p.cubase.cursor == 5);
    }
    {
        Player p;
        p.cubase.cycle = true;
        p.ask(kCycle);
        p.cubase.cycle = false;
        p.did(kStop);
        CHECK(!p.cubase.cycle && p.asBefore());
    }
    {
        Player p;                       // while he records, nothing is done
        p.cubase.recording = p.cubase.playing = true;
        CHECK(p.did(kOnce) == "recording" && p.cubase.cursor == 5 && p.cubase.right == 16);
        CHECK(p.did(kStop) == "recording" && p.cubase.playing);
        CHECK(p.did("{'action':'status'}") == "status");
    }
    {
        Player p;                       // he begins to record during a range: all of it is let go
        p.ask(kCycle);
        p.cubase.recording = true;
        p.wait(1000);
        p.cubase.recording = p.cubase.playing = false;
        p.wait(1000);
        CHECK(p.cubase.cycle && p.cubase.left == 32 && p.cubase.cursor != 5);
    }
    {
        Player p;                       // he is playing: it goes where the client says, and says so
        p.cubase.playing = true;
        const Json r = p.ask("{'action':'play','from_bar':9}");
        CHECK(r["did"].str() == "playing" && r["was_playing"].boolOr(false) && p.cubase.cursor == 32);
    }
    {
        Player p;                       // his playback is stopped, and nothing is given back
        p.cubase.playing = true;
        CHECK(p.did(kStop) == "stopped" && !p.cubase.playing && p.cubase.cursor == 5);
        CHECK(p.did(kStop) == "not_playing");
    }
    {
        Player p;                       // a second range: what comes back is still what he had
        p.ask(kCycle);
        p.wait(500);
        CHECK(p.ask("{'action':'play','from_bar':13,'to_bar':13,'cycle':true}")["was_playing"].isNull());
        CHECK(p.cubase.left == 48 && p.cubase.right == 52);
        p.did(kStop);
        CHECK(!p.cubase.cycle && p.asBefore());
    }
    {
        Player p;                       // a cycle, then once: the locators of the cycle do not stay
        p.ask(kCycle);
        p.ask(kOnce);
        CHECK(!p.cubase.cycle && p.cubase.left == 0 && p.cubase.right == 16);
        p.wait(6000);
        CHECK(!p.cubase.playing && !p.cubase.cycle && p.asBefore());
    }
    {
        Player p;                       // what he has set between two ranges is what comes back
        p.ask(kCycle);
        p.cubase.left = 8;
        p.cubase.right = 24;
        p.ask(kCycle);
        p.did(kStop);
        CHECK(p.cubase.left == 8 && p.cubase.right == 24 && p.cubase.cursor == 5);
    }
    {
        Player p;                       // from a range to a bar: the range is over, the cursor goes where it was asked
        p.ask(kCycle);
        CHECK(p.did("{'action':'play','from_bar':5}") == "playing" && !p.cubase.cycle && p.cubase.left == 0 && p.cubase.right == 16 && p.cubase.cursor == 16);
    }
    {
        Player p;                       // another project: nothing there is touched
        p.ask(kCycle);
        p.cubase.openProject("Other");
        p.cubase.turn();
        p.cubase.playing = false;
        p.wait(2000);
        CHECK(p.cubase.left == 32 && p.cubase.cycle);
    }
    {
        Player p;                       // Cubase does not begin
        p.cubase.deaf = true;
        CHECK(p.did(kCycle) == "not_started" && !p.cubase.cycle && p.asBefore());
    }
    {
        Player p;                       // an import or a render runs
        p.cubase.job = [] {};
        p.cubase.jobLeft = 1000;
        CHECK(p.did(kOnce) == "busy" && p.cubase.cursor == 5);
    }
    {
        Player p;                       // locators he had empty come back as they were
        p.cubase.left = p.cubase.right = 12;
        p.ask(kCycle);
        p.did(kStop);
        CHECK(p.cubase.left == 12 && p.cubase.right == 12);
    }
    {
        Player p;
        CHECK(p.ask("{'action':'play','from_bar':200}")["why"].str() == "the project goes from bar 1 to bar 100");
        CHECK(p.ask("{'action':'play','from_bar':9,'to_bar':8}")["why"].str() == "\"to_bar\" is before \"from_bar\"");
        CHECK(p.ask("{'action':'play','to_bar':8}")["did"].str() == "bad_range" && p.ask("{'action':'play','from_bar':1,'cycle':true}")["did"].str() == "bad_range");
        CHECK(!p.cubase.playing && p.cubase.cursor == 5);
    }
    {
        Player p;                       // from a beat to a beat
        const Json r = p.ask("{'action':'play','from':[9,3],'to':[10,2]}");
        CHECK(r["did"].str() == "range" && p.cubase.cursor == 34);
        p.wait(1300);
        CHECK(p.cubase.playing);
        p.wait(1000);
        CHECK(!p.cubase.playing && p.asBefore());
    }
    {
        Player p;                       // the same as a cycle, and a bar at one end
        CHECK(p.did("{'action':'play','from':[9,3],'to_bar':10,'cycle':true}") == "cycle" && p.cubase.left == 34 && p.cubase.right == 40);
        p.did(kStop);
        CHECK(p.ask("{'action':'play','from':[9,3],'to':[9,3]}")["why"].str() == "the end is not after the beginning");
        CHECK(p.ask("{'action':'play','from':[9,9],'to':[10,1]}")["why"].str().starts_with("\"from\": bar 9 has no beat 9"));
        CHECK(p.did("{'action':'play','from':[9,1],'from_bar':9}") == "bad_range" && p.did("{'action':'play','to':[9,1]}") == "bad_range" && p.asBefore());
    }
    {
        Player p;                       // set: it stays, nothing plays, and the answer says how it was
        const Json r = p.ask("{'action':'set','cursor':[5,2],'locators':[[9,3],[17,1]],'cycle':true}");
        CHECK(r["did"].str() == "set" && !p.cubase.playing && p.cubase.cursor == 17 && p.cubase.left == 34 && p.cubase.right == 64 && p.cubase.cycle);
        CHECK(r["cursor"].dump() == "[5,2]" && r["locators"].dump() == "[[9,3],[17,1]]" && r["cycle"].boolOr(false));
        CHECK(r["before"].dump() == "{\"cycle\":false,\"cursor\":[2,2],\"locators\":[[1,1],[5,1]]}");
        p.wait(2000);
        CHECK(p.cubase.cursor == 17 && p.cubase.left == 34 && p.cubase.cycle);
        CHECK(p.did("{'action':'set','cursor':[2,2],'locators':[[1,1],[5,1]],'cycle':false}") == "set" && p.asBefore() && !p.cubase.cycle);
    }
    {
        Player p;                       // what only "play" takes is said, not left out in silence
        const Json r = p.ask("{'action':'set','cursor':[5,2],'from_bar':9,'to_bar':17}");
        CHECK(r["did"].str() == "bad_range" && r["why"].str() == "\"set\" does not take \"from_bar\": it takes \"cursor\", \"locators\" and \"cycle\"");
        CHECK(p.did("{'action':'set','cycle':true,'to':[9,1]}") == "bad_range" && p.asBefore() && !p.cubase.cycle);
    }
    {
        Player p;                       // one of them only: the others are not touched
        p.ask("{'action':'set','cursor':[5,1]}");
        CHECK(p.cubase.cursor == 16 && p.cubase.left == 0 && p.cubase.right == 16 && !p.cubase.cycle);
        p.ask("{'action':'set','cycle':true}");
        CHECK(p.cubase.cursor == 16 && p.cubase.cycle && p.cubase.right == 16);
    }
    {
        Player p;                       // during a range of ours: it is over, what was his is what was before, and what is set stays
        p.ask(kCycle);
        p.wait(500);
        const Json r = p.ask("{'action':'set','locators':[[13,1],[14,1]]}");
        CHECK(r["before"].dump() == "{\"cycle\":false,\"cursor\":[2,2],\"locators\":[[1,1],[5,1]]}");
        CHECK(p.cubase.playing && !p.cubase.cycle && p.cubase.left == 48 && p.cubase.right == 52);
        p.did(kStop);
        p.wait(1000);
        CHECK(p.cubase.left == 48 && p.cubase.right == 52 && p.cubase.cursor != 5);
    }
    {
        Player p;                       // nothing to set, places that are none, and not while he records
        CHECK(p.did("{'action':'set'}") == "bad_range" && p.did("{'action':'set','locators':[[1,1]]}") == "bad_range");
        CHECK(p.ask("{'action':'set','cursor':[200,1]}")["did"].str() == "bad_range");
        p.cubase.recording = true;
        CHECK(p.did("{'action':'set','cursor':[9,1]}") == "recording" && p.cubase.cursor == 5);
    }
    {
        Player p;
        const Json r = p.ask("{'action':'status'}");
        CHECK(!r["playing"].boolOr(true) && r["cursor"].dump() == "[2,2]" && r["locators"].dump() == "[[1,1],[5,1]]" && p.cubase.cursor == 5);
    }
}
