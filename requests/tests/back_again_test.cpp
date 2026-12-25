// What a round took out comes back as a new object of Cubase, with another number: a plug-in, a part, notes. The older rounds that
// were about it still can be put back. What he has taken out and put in again himself is another one.
#include <algorithm>

#include "chain_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using C = host::FakeCubase;
constexpr int kCurve = 6;                       // CU_AUTO_PARAMETER

struct Again : ChainWorld {
    std::string plugin(uint64_t track, int slot = -1) { return "'plugin':'" + pluginIdOf(track, slot) + "'"; }
    std::string curve(const std::string& on) { return kindStep("automation.write", on + ",'parameter':7,'points':[[1,1,0.2],[3,1,0.8]]"); }
    std::string value(const std::string& on, const char* to = "0.9") { return kindStep("parameter.set", on + ",'parameter':7,'to_value':" + to); }
    // A round of its own.
    std::string round(const std::string& step)
    {
        run("[" + step + "]");
        CHECK(stepState(0) == "done");
        if (stepState(0) != "done") printf("  %s\n", result().dump().c_str());
        w.finish();
        settle();
        return "r" + std::to_string(++rounds);
    }
    void back(const std::string& r, bool client = false)
    {
        settle();
        if (client) w.desk->goBack(kStudio, r);
        else w.desk->putBack(std::stoull(r.substr(1)));     // his click: a client's is refused while something of his lies on top
        for (int i = 0; i < 100 && (*w.desk->history(r, false))["state"].str() == "putting_back"; ++i) w.run(), later();
        w.run();
        settle();
    }
    std::string state(const std::string& r)
    {
        w.desk->open(std::stoull(r.substr(1)));
        return (*w.desk->history(r, false))["state"].str();
    }
    // With anything in them: an emptied one stays in the list.
    size_t curves(uint64_t track)
    {
        const auto& all = cubase.track(track)->curves;
        return (size_t)std::count_if(all.begin(), all.end(), [](const C::Curve& c) { return !c.points.empty(); });
    }
    std::string all(const std::string& r) { return w.desk->history(r, false)->dump(); }
    // Refused: the plug-in is not there.
    bool isGone(const std::string& r)
    {
        const bool is = state(r) == "not_put_back" && all(r).find("The plug-in was removed, moved or replaced.") != std::string::npos;
        if (!is) printf("  %s\n", all(r).c_str());
        return is;
    }
    bool isBack(const std::string& r)
    {
        const bool is = state(r) == "put_back";
        if (!is) printf("  %s\n", all(r).c_str());
        return is;
    }
    // He takes the first plug-in of the track out, and puts the same in again.
    void byHand(uint64_t track, bool again = true)
    {
        C::Device d = *std::find_if(cubase.devices.begin(), cubase.devices.end(), [&](const C::Device& x) { return x.channel == cubase.track(track)->channel; });
        std::erase_if(cubase.devices, [&](const C::Device& x) { return x.id == d.id; });
        std::erase_if(cubase.track(track)->curves, [&](const C::Curve& c) { return c.device == d.id; });
        d.id = cubase.next++;
        if (again) cubase.devices.push_back(d);
        later();
    }
    int rounds = 0;
};

struct OnVox : Again {
    uint64_t vox = cubase.addTrack(C::kAudio, "Vox");
    OnVox()
    {
        cubase.addInsert(vox, 0, "Echo");
        echo()->param = "Cutoff";                       // as in one that is loaded
    }
    C::Device* echo() { return cubase.device(vox, 0); }
};

// As it was seen: a curve, the plug-in goes and comes back with the curve, and then the curve goes.
void aCurve()
{
    for (const bool clients : { false, true }) {
        OnVox s;
        const uint64_t was = s.echo()->id;
        const std::string id = s.pluginIdOf(s.vox, 0), first = s.round(s.curve(s.plugin(s.vox, 0)));
        s.echo()->automated = true;
        const std::string second = s.round(kindStep("insert.remove", s.plugin(s.vox, 0)));
        CHECK(!s.echo() && s.state(first) == "done" && s.all(first).find("\"replaced\"") != std::string::npos);
        s.back(second, clients);
        CHECK(s.echo() && s.echo()->id != was && s.curves(s.vox) == 1 && s.cubase.track(s.vox)->curves[0].device == s.echo()->id && s.isBack(second));
        CHECK(s.pluginIdOf(s.vox, 0) == id);
        s.back(first, clients);             // nobody has looked at it since
        CHECK(s.isBack(first) && !s.curves(s.vox) && s.echo());
    }
}

// All that can be about an insert, in rounds of their own, and the plug-in goes and comes back twice.
void everythingOnAnInsert()
{
    for (const bool newestFirst : { true, false }) {
        OnVox s;
        s.cubase.addInsert(s.vox, 2, "Plain EQ");
        const std::string echo = s.plugin(s.vox, 0);
        std::vector<std::string> older = { s.round(s.value(echo)), s.round(kindStep("insert.bypass", echo + ",'bypass':true")), s.round(kindStep("insert.move", echo + ",'slot':2")) };
        CHECK(s.cubase.device(s.vox, 1)->value == 0.9 && s.cubase.device(s.vox, 1)->bypassed);
        const std::string gone = s.round(kindStep("insert.remove", echo));
        s.back(gone);
        CHECK(s.isBack(gone) && s.cubase.device(s.vox, 1)->value == 0.9 && s.cubase.device(s.vox, 1)->bypassed);
        s.cubase.device(s.vox, 1)->slot = 5;            // he moves it, and it is not gone
        s.later();
        CHECK(s.isBack(gone));
        s.cubase.device(s.vox, 5)->slot = 1;
        s.later();
        const std::string other = s.round(kindStep("insert.replace", echo + ",'effect':'Plain EQ'"));       // the client goes on with its id
        s.back(other);
        CHECK(s.isBack(other) && s.cubase.device(s.vox, 1)->name == "Echo");
        if (newestFirst) std::reverse(older.begin(), older.end());
        for (const std::string& r : older) s.back(r);
        for (const std::string& r : older) CHECK(s.isBack(r));
        CHECK(s.isBack(gone) && s.isBack(other));
        const C::Device* d = s.cubase.device(s.vox, 0);
        CHECK(d && d->name == "Echo" && d->value == 0.5 && !d->bypassed && s.cubase.device(s.vox, 2)->name == "Plain EQ" && !s.cubase.device(s.vox, 1) && !s.cubase.mixed);
    }
}

// The plug-in itself is of an older round, or one was in its place: these go back too.
void aPluginOfOurs()
{
    OnVox s;
    const std::string added = s.round(kindStep("insert.add", "'track':'" + s.track("Vox") + "','effect':'Plain EQ','slot':2")), set = s.round(s.value(s.plugin(s.vox, 1)));
    const std::string replaced = s.round(kindStep("insert.replace", s.plugin(s.vox, 0) + ",'effect':'Plain EQ'"));
    const std::string one = s.round(kindStep("insert.remove", s.plugin(s.vox, 1))), two = s.round(kindStep("insert.remove", s.plugin(s.vox, 0)));
    s.back(one);
    s.back(two);
    CHECK(s.cubase.devices.size() == 2 && s.cubase.device(s.vox, 1)->value == 0.9);
    s.back(replaced);
    CHECK(s.echo()->name == "Echo" && s.isBack(replaced));
    s.back(set);
    CHECK(s.isBack(set) && s.cubase.device(s.vox, 1)->value == 0.5);
    s.back(added);
    CHECK(s.isBack(added) && !s.cubase.device(s.vox, 1) && s.cubase.devices.size() == 1);
    CHECK(s.isBack(one) && s.isBack(two));              // the slot is empty again, and nobody has removed it a second time
    s.echo()->slot = 4;                                 // nor when he moves away what is there now
    s.later();
    CHECK(s.isBack(two));
}

void anInstrument()
{
    Again s;
    const std::string mine = ChainWorld::vital("Mine", 33);
    const uint64_t t = s.instrument("Lead", "Vital", mine, "Mine");
    const std::string on = s.plugin(t);
    const std::string value = s.round(s.value(on)), sound = s.round(kindStep("sound.set", on + ",'sound':'" + s.soundIdOf("Glass") + "'")), curve = s.round(s.curve(on));
    s.cubase.device(t)->automated = true;
    const std::string other = s.round(kindStep("instrument.set", "'track':'" + s.track("Lead") + "','instrument':'Retrologue'"));
    CHECK(s.cubase.device(t)->name == "Retrologue" && !s.curves(t));
    s.back(other);
    CHECK(s.isBack(other) && s.cubase.device(t)->preset == "Glass" && s.curves(t) == 1);
    s.back(curve);
    CHECK(s.isBack(curve) && !s.curves(t));
    s.back(sound);
    CHECK(s.isBack(sound) && s.cubase.device(t)->state == mine && s.cubase.device(t)->preset == "Mine");
    s.back(value);
    CHECK(s.isBack(value) && s.cubase.device(t)->value == 0.5);
}

// His hand: the same kind in the same slot, and yet another one. Nothing is written to it, and no round passes for put back.
void hisOwnIsAnother()
{
    using Make = std::string (*)(OnVox&);
    const Make kinds[] = {
        [](OnVox& s) { return s.curve(s.plugin(s.vox, 0)); },
        [](OnVox& s) { return s.value(s.plugin(s.vox, 0)); },
        [](OnVox& s) { return kindStep("insert.bypass", s.plugin(s.vox, 0) + ",'bypass':true"); },
        [](OnVox& s) { return kindStep("insert.switch", s.plugin(s.vox, 0) + ",'on':false"); },
        [](OnVox& s) { return kindStep("insert.move", s.plugin(s.vox, 0) + ",'slot':3"); },
    };
    for (const Make make : kinds)
        for (const bool again : { true, false }) {      // or he only takes it out
            OnVox s;
            const std::string r = s.round(make(s));
            s.byHand(s.vox, again);
            const std::vector<C::Device> was = s.cubase.devices;
            CHECK(s.state(r) == "done");
            s.back(r);
            CHECK(s.isGone(r));
            CHECK(s.cubase.devices.size() == was.size() && (!again || (was[0].id == s.cubase.devices[0].id && was[0].slot == s.cubase.devices[0].slot && was[0].value == s.cubase.devices[0].value && was[0].bypassed == s.cubase.devices[0].bypassed)));
        }

    Again i;
    const uint64_t t = i.instrument("Lead", "Vital", ChainWorld::vital("Mine", 33), "Mine");
    const std::string r = i.round(kindStep("sound.set", i.plugin(t) + ",'sound':'" + i.soundIdOf("Glass") + "'"));
    i.byHand(t);
    i.back(r);
    CHECK(i.isGone(r) && i.cubase.device(t)->preset == "Glass");
}

// Taken out by a round, and he puts one in himself: the round has nothing left to do, and the older one is not back.
void hisInOurPlace()
{
    OnVox s;
    const std::string first = s.round(s.curve(s.plugin(s.vox, 0)));
    s.round(kindStep("insert.remove", s.plugin(s.vox, 0)));
    s.cubase.addInsert(s.vox, 0, "Echo");
    s.later();
    s.back(first);
    CHECK(s.isGone(first));
}

// A track that comes back with Cubase's Undo keeps its numbers, but its plug-ins count their parameters anew.
void aTrack()
{
    OnVox s;
    const std::string first = s.round(s.value(s.plugin(s.vox, 0))), gone = s.round("{'kind':'track.delete','track':'" + s.track("Vox") + "'}");
    s.back(gone);
    CHECK(s.isBack(gone) && s.echo());
    s.echo()->generation = 9;
    s.back(first);
    CHECK(s.isBack(first) && s.echo()->value == 0.5);

    const std::string second = s.round(s.value(s.plugin(s.vox, 0)));
    s.echo()->generation = 10;
    s.echo()->param = "Feedback";                       // that number means something else now
    s.back(second);
    CHECK(s.state(second) == "not_put_back" && s.echo()->value == 0.9);
}

// The input of its side-chain is another bus then.
void aSideChain()
{
    OnVox s;
    s.cubase.addTrack(C::kFx, "Hall");
    const uint64_t bass = s.cubase.addTrack(C::kAudio, "Bass");
    s.cubase.sideChains = { "Vox: Ins. 1 - Echo" };
    s.cubase.sideChainBus = 40;
    host::Send& send = s.cubase.channel(bass).sends[0];
    send = { true, false, -3, 6.02, "", { host::Destination::Kind::SideChain, "Vox: Ins. 1 - Echo", 0, 40 } };
    const std::string first = s.round(kindStep("send.set", "'track':'" + s.track("Bass") + "','send':1,'to':'Hall'"));
    const std::string gone = s.round(kindStep("insert.remove", s.plugin(s.vox, 0)));
    s.back(gone);
    s.cubase.sideChainBus = 41;
    s.back(first);
    CHECK(s.isBack(first) && send.to.kind == host::Destination::Kind::SideChain && send.to.bus == 41);
}

struct Song : Again {
    uint64_t bass = cubase.addTrack(C::kMidi, "Bass"), verse = cubase.addPart(bass, 0, 16, "Verse");
    Song()
    {
        for (int i = 0; i < 3; ++i) cubase.addNote(verse, { (double)i, 1, 36 + i, 100, 0 });
    }
    std::string part() { return "'part':'" + host::partId(verse) + "'"; }
    std::map<uint64_t, C::Part>& parts() { return cubase.track("Bass")->parts; }
    std::string pitches()
    {
        std::vector<int> found;
        for (const auto& [id, p] : parts())
            for (const auto& [n, note] : p.notes) found.push_back(note.pitch);
        std::sort(found.begin(), found.end());
        std::string out;
        for (int p : found) out += std::to_string(p) + ' ';
        return out;
    }
};

// A part that was written again: its name, its notes and its controllers are those of the rounds before.
void aPart()
{
    for (const bool twice : { false, true }) {
        Song s;
        const std::string named = s.round("{'kind':'part.rename'," + s.part() + ",'name':'Chorus'}"), higher = s.round("{'kind':'notes.change'," + s.part() + ",'transpose':12}");
        const std::string wrote = s.round("{'kind':'notes.write'," + s.part() + ",'notes':[[90,1,1,1,100]]}");
        const std::string wheel = s.round("{'kind':'controllers.write'," + s.part() + ",'controller':1,'points':[[1,1,0],[2,1,90]]}");
        for (int i = 0; i < (twice ? 2 : 1); ++i) {
            const std::string gone = s.round("{'kind':'part.delete'," + s.part() + "}");
            CHECK(s.parts().empty());
            s.his();
            s.back(gone);
            CHECK(s.isBack(gone) && s.parts().size() == 1 && !s.parts().count(s.verse) && s.pitches() == "48 49 50 90 ");
        }
        s.back(wheel);
        CHECK(s.isBack(wheel) && s.parts().begin()->second.controllers.empty());
        s.back(higher);
        CHECK(s.isBack(higher) && s.pitches() == "36 37 38 90 ");
        s.back(wrote);
        CHECK(s.isBack(wrote) && s.pitches() == "36 37 38 ");
        s.back(named);
        CHECK(s.isBack(named) && s.parts().begin()->second.name == "Verse");
    }
}

void notes()
{
    Song s;
    const std::string higher = s.round("{'kind':'notes.change'," + s.part() + ",'transpose':12}"), wrote = s.round("{'kind':'notes.write'," + s.part() + ",'notes':[[90,1,1,1,100]]}");
    const std::string gone = s.round("{'kind':'notes.delete'," + s.part() + ",'lowest':49}");
    CHECK(s.pitches() == "48 ");
    s.his();
    s.back(gone);
    CHECK(s.isBack(gone) && s.pitches() == "48 49 50 90 ");
    s.back(wrote);
    CHECK(s.isBack(wrote) && s.pitches() == "48 49 50 ");
    s.back(higher);
    CHECK(s.isBack(higher) && s.pitches() == "36 37 38 ");
}

// He undoes the put back, what was on top of it, and the deletion: the part he had is there again under its own number.
void undoneByHim()
{
    Song s;
    const std::string named = s.round("{'kind':'part.rename'," + s.part() + ",'name':'Chorus'}"), gone = s.round("{'kind':'part.delete'," + s.part() + "}");
    s.his();
    s.back(gone);
    CHECK(s.parts().size() == 1 && !s.parts().count(s.verse));
    for (int i = 0; i < 3; ++i) s.cubase.undo();
    s.later();
    CHECK(s.parts().count(s.verse) && host::readPart(s.verse));
    s.his();
    s.back(named);
    CHECK(s.isBack(named) && s.parts().at(s.verse).name == "Verse");
}

// Another project comes in between: a plug-in keeps its number while its project is open.
void projectsBetween()
{
    OnVox s;
    const uint64_t song = s.cubase.key;
    const std::string first = s.round(s.value(s.plugin(s.vox, 0))), gone = s.round(kindStep("insert.remove", s.plugin(s.vox, 0)));
    s.back(gone);
    s.cubase.openProject("Other");
    s.later();
    s.cubase.switchTo(song);
    s.later();
    s.later();
    s.back(first);
    CHECK(s.isBack(first) && s.cubase.device(s.cubase.track("Vox")->handle, 0)->value == 0.5);
}

} // namespace

void backAgainTests()
{
    aCurve();
    everythingOnAnInsert();
    aPluginOfOurs();
    anInstrument();
    hisOwnIsAnother();
    hisInOurPlace();
    aTrack();
    aSideChain();
    aPart();
    notes();
    undoneByHim();
    projectsBetween();
}
