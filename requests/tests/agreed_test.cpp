// A round goes back although he has changed some of it since, because he has agreed: every kind of step that can hold back for that.
#include "chain_world.h"

using namespace cunductor;
using namespace cunductor::requests;
using host::Answer;

namespace {

using C = host::FakeCubase;
using Is = std::function<bool()>;

const Json* change(const Json& list, int64_t n)
{
    for (const Json& c : list.items())
        if (c["change"].intOr(0) == n) return &c;
    return nullptr;
}

// Change n of the only round is not as we left it. It stays, and the client is told what is there; then he agrees to it.
Json overHis(SongWorld& s, int64_t n, const std::string& his, const Is& hisIsThere, const Is& before)
{
    s.w.finish();
    if ((*s.w.desk->goBack(kStudio, "r1"))["reason"].str() == "not_on_top") s.w.desk->putBack(1);
    s.w.run();
    const Json first = *s.w.desk->backResult("r1");
    const Json* held = change(first["held_back"], n);
    const bool told = held && (*held)["now"].str() == his && (*held)["with_consent"].boolOr(false) && !(*held)["wanted"].isNull() && !(*held)["why"].str().empty();
    CHECK(first["over"].boolOr(false) && first["state"].str() != "put_back" && told && hisIsThere());
    if (!told) printf("  %s\n", first.dump().c_str());

    s.w.desk->goBack(kStudio, "r1", { false, { n } });
    s.w.run();
    const Json then = *s.w.desk->backResult("r1");
    const Json* went = change(then["overwrote"], n);
    CHECK(went && (*went)["overwrote"].str() == his && (*went)["state"].str() == "put_back" && !change(then["held_back"], n) && before());
    if (!went) printf("  %s\n", then.dump().c_str());
    s.w.desk->showPanel();
    s.w.desk->open(1);
    CHECK(s.w.view.opened->changes[(size_t)n - 1].message == "You had changed this (" + his + "). Put back anyway.");
    const Json history = (*s.w.desk->history("r1", false))["changes"].items()[(size_t)n - 1];
    CHECK(history["overwrote"].str() == his && history["change"].intOr(0) == n);
    return history["overwrote_as"];
}

std::string mix(const std::string& track, const std::string& what) { return "{'kind':'mix.set','track':'" + track + "'," + what + "}"; }

void theFader()
{
    SongWorld s;
    const uint64_t a = s.cubase.addTrack(C::kAudio, "Vox"), b = s.cubase.addTrack(C::kAudio, "Drums"), c = s.cubase.addTrack(C::kAudio, "Bass");
    s.run("[" + mix(s.track("Vox"), "'volume':'-6'") + "," + mix(s.track("Drums"), "'volume':'-6'") + "," + mix(s.track("Bass"), "'pan':'L20'") + "]");
    s.w.finish();
    s.cubase.channel(b).volume = -10.9;
    s.cubase.channel(c).pan = 30;
    s.w.desk->goBack(kStudio, "r1");
    s.w.run();
    Json j = *s.w.desk->backResult("r1");
    CHECK(j["state"].str() == "partly_put_back" && j["went_back"].intOr(0) == 1 && j["held_back"].items().size() == 2 && j["overwrote"].items().empty() && s.cubase.channel(a).volume == 0);
    const Json& held = j["held_back"].items()[0];
    CHECK(held["old"].str() == "0.00 dB" && held["wanted"].str() == "-6.00 dB" && held["now"].str() == "-10.90 dB" && held["round"].str() == "r1" && held["target"].items()[0].str() == "Drums");

    s.w.desk->goBack(kStudio, "r1", { false, { 2 } });      // the one he has named
    s.w.run();
    CHECK(s.cubase.channel(b).volume == 0 && s.cubase.channel(c).pan == 30 && (*s.w.desk->backResult("r1"))["held_back"].items().size() == 1);
    s.w.desk->goBack(kStudio, "r1");                        // it was for that one call
    s.w.run();
    CHECK(s.cubase.channel(c).pan == 30);
    CHECK((*s.w.desk->goBack(kStudio, "r1", { false, { 4 } }))["reason"].str() == "no_such_change" && !s.w.desk->occupied());

    SongWorld all;                                          // said beforehand: at once
    const uint64_t d = all.cubase.addTrack(C::kAudio, "Vox");
    all.run("[" + mix(all.track("Vox"), "'volume':'-6'") + "]");
    all.w.finish();
    all.cubase.channel(d).volume = -3;
    CHECK(all.w.desk->goBack(kStudio, "r1", { true, {} }));
    all.w.run();
    j = *all.w.desk->backResult("r1");
    CHECK(all.cubase.channel(d).volume == 0 && j["state"].str() == "put_back" && j["held_back"].items().empty() && j["overwrote"].items()[0]["overwrote"].str() == "-3.00 dB");
    CHECK(all.stepState(0) == "put_back" && (*all.w.desk->history("r1", false))["changes"].items()[0]["overwrote"].str() == "-3.00 dB");

    all.w.ahead = false;                                    // his words open nothing: that is the button's
    all.w.desk->modeChanged();
    CHECK((*all.w.desk->goBack(kStudio, "r1", { true, {} }))["reason"].str() == "read_only");
}

// He does not want his changes watched: all goes back at the first word, from the client and from the panel.
void notWatched()
{
    for (const bool client : { true, false }) {
        SongWorld s;
        const uint64_t a = s.cubase.addTrack(C::kAudio, "Vox");
        s.run("[" + mix(s.track("Vox"), "'volume':'-6'") + ",{'kind':'track.create','type':'midi','name':'Bass'}]");
        s.w.finish();
        s.cubase.channel(a).volume = -3;
        s.cubase.edit("Add Drums", [](C& c) { c.addTrack(C::kAudio, "Drums"); });
        CHECK((*s.w.desk->goBack(kStudio, "r1"))["reason"].str() == "not_on_top");
        s.w.watches = false;                                // while the round is open
        if (client) CHECK((*s.w.desk->goBack(kStudio, "r1"))["state"].str() == "putting_back");
        else s.w.desk->putBack(1);
        s.w.run();
        const Json j = *s.w.desk->backResult("r1");
        CHECK(j["state"].str() == "put_back" && j["held_back"].items().empty() && j["overwrote"].items().size() == 1 && j["overwrote"].items()[0]["overwrote"].str() == "-3.00 dB");
        CHECK(s.cubase.channel(a).volume == 0 && !s.cubase.track("Bass") && !s.cubase.track("Drums") && j["went_too"].dump() == "[\"Add Drums\"]");
    }
}

// What moves along with it is told by name.
void theOthers()
{
    SongWorld s;
    const uint64_t one = s.cubase.addTrack(C::kAudio, "Vox 1"), two = s.cubase.addTrack(C::kAudio, "Vox 2"), vca = s.cubase.addTrack(C::kVca, "VCA 1");
    s.cubase.links.push_back({ 1, { one, two }, vca });
    s.run("[" + mix(s.track("VCA 1"), "'volume':'-6'") + "]");
    s.cubase.channel(two).volume = -20;
    s.w.finish();
    s.w.desk->putBack(1);
    s.w.run();
    const Json j = *s.w.desk->backResult("r1");              // the fader itself is back
    CHECK(j["state"].str() == "partly_put_back" && j["held_back"].items()[0]["partly"].boolOr(false) && s.cubase.channel(vca).volume == 0);
    overHis(s, 1, "Vox 2 at -20.00 dB", [&] { return s.cubase.channel(two).volume == -20; }, [&] { return s.cubase.channel(one).volume == 0 && s.cubase.channel(two).volume == 0; });
}

// A row of his on top holds the whole round up, unless he has agreed: then it goes along.
void aRowOfHis()
{
    SongWorld s;
    s.run("[{'kind':'track.create','type':'midi','name':'Bass'}]");
    s.w.finish();
    s.cubase.edit("Add Vox", [](C& c) { c.addTrack(C::kAudio, "Vox"); });
    CHECK((*s.w.desk->goBack(kStudio, "r1"))["reason"].str() == "not_on_top" && s.cubase.track("Bass"));
    const Json j = *s.w.desk->goBack(kStudio, "r1", { true, {} });
    CHECK(j["round"].str() == "r1" && j["with"].items().empty());
    s.w.run();
    CHECK(!s.cubase.track("Bass") && !s.cubase.track("Vox") && (*s.w.desk->backResult("r1"))["state"].str() == "put_back");

    SongWorld w;                                            // it comes while a menu holds it up
    w.run("[{'kind':'track.create','type':'midi','name':'Bass'}]");
    w.w.finish();
    w.w.going = say("a menu or a list is open in Cubase");
    const Json on = *w.w.desk->goBack(kStudio, "r1");
    CHECK(on["state"].str() == "putting_back" && !on["over"].boolOr(true) && on["waiting_for"].str() == w.w.going);
    w.w.going.clear();
    w.his();
    w.w.run();
    const Json off = *w.w.desk->backResult("r1");
    CHECK(off["state"].str() == "not_taken" && off["over"].boolOr(false) && off["reason"].str() == "not_on_top" && off["row"].str() == "His" && w.cubase.track("Bass"));
}

// Tracks and parts with what he has put on them. Cubase's Undo brings them again: one row of ours.
void tracksAndParts()
{
    SongWorld t;
    t.run("[{'kind':'track.create','type':'midi','name':'Bass'}]");
    t.cubase.edit("His", [](C& c) {
        c.addPart(c.track("Bass")->handle, 0, 4, "Mine");
        c.channel(c.track("Bass")->handle).volume = 50;
        c.track("Bass")->name = "Sub";
    });
    overHis(t, 1, "the track was renamed, and there is a part on the track that is not from this task, and volume, pan or mute of the track were changed",
            [&] { return t.cubase.track("Sub") != nullptr; }, [&] { return t.cubase.tracks.empty(); });
    t.cubase.undo();
    CHECK(t.cubase.track("Sub"));

    for (const Answer more : { Answer::Yes, Answer::Unknown }) {        // also where nobody can tell whether there is something
        SongWorld u;
        u.run("[{'kind':'track.create','type':'midi','name':'Bass'}]");
        u.w.finish();
        u.cubase.track("Bass")->more = more;
        u.his();
        u.w.desk->putBack(1);
        u.w.run();
        const Json j = *u.w.desk->backResult("r1");
        CHECK(u.cubase.track("Bass") && j["held_back"].items()[0]["with_consent"].boolOr(false));
        u.w.desk->goBack(kStudio, "r1", { true, {} });
        u.w.run();
        CHECK(!u.cubase.track("Bass"));
    }

    void (*const kHis[])(C&) = {
        [](C& c) { c.track("Keys")->parts.begin()->second.end = 12; },
        [](C& c) { c.addNote(c.track("Keys")->parts.begin()->first, { 0, 1, 60, 90, 0 }); },
        [](C& c) { c.track("Keys")->parts.begin()->second.copies = { Answer::Yes, 2 }; },
    };
    const char* const kWords[] = { "the part was moved, resized or renamed", "there are notes in the part that are not from this task", "the part has shared copies now" };
    for (size_t i = 0; i < 3; ++i) {
        SongWorld p;
        p.cubase.addTrack(C::kMidi, "Keys");
        p.run("[{'kind':'part.create','track':'" + p.track("Keys") + "','bar':1,'bars':2}]");
        p.cubase.edit("His", kHis[i]);
        overHis(p, 1, kWords[i], [&] { return p.cubase.track("Keys")->parts.size() == 1; }, [&] { return p.cubase.track("Keys")->parts.empty(); });
    }

    SongWorld l;                                            // he has locked it: that is not to be overridden
    l.cubase.addTrack(C::kMidi, "Keys");
    l.run("[{'kind':'part.create','track':'" + l.track("Keys") + "','bar':1,'bars':2}]");
    l.w.finish();
    l.cubase.edit("His", [](C& c) { c.track("Keys")->parts.begin()->second.locked = true; });
    l.w.desk->goBack(kStudio, "r1", { false, { 1 } });
    l.w.run();
    const Json j = *l.w.desk->backResult("r1");
    CHECK(l.cubase.track("Keys")->parts.size() == 1 && j["state"].str() == "not_put_back" && !j["held_back"].items()[0]["with_consent"].boolOr(true));

    SongWorld v;
    const uint64_t vox = v.cubase.addTrack(C::kAudio, "Vox");
    v.cubase.track(vox)->events = "a take";
    v.run("[{'kind':'version.create','track':'" + v.track("Vox") + "','copy':true}]");
    v.cubase.edit("His", [](C& c) { c.track("Vox")->events += ", cut"; });
    overHis(v, 1, "the new version was changed", [&] { return v.cubase.track("Vox")->versions.size() == 2; },
            [&] { return v.cubase.track("Vox")->versions.size() == 1 && v.cubase.track("Vox")->events == "a take"; });
}

// Names, places and colours.
void oldAndNewValues()
{
    SongWorld s;
    s.cubase.addTrack(C::kMidi, "Keys");
    s.cubase.addPart(s.cubase.track("Keys")->handle, 0, 8, "Verse");
    const std::string part = "'part':'" + host::partId(s.cubase.track("Keys")->parts.begin()->first) + "'";
    s.run("[{'kind':'track.rename','track':'" + s.track("Keys") + "','name':'Piano'},{'kind':'part.move'," + part + ",'bar':5},{'kind':'part.rename'," + part + ",'name':'Chorus'}]");
    s.cubase.edit("His", [](C& c) {
        c.tracks[0].name = "Rhodes";
        auto& p = c.tracks[0].parts.begin()->second;
        p.start = 32, p.end = 40, p.name = "Bridge";
    });
    const auto verse = [&]() -> const auto& { return s.cubase.tracks[0].parts.begin()->second; };
    overHis(s, 1, "Rhodes", [&] { return s.cubase.track("Rhodes") != nullptr; }, [&] { return s.cubase.track("Keys") != nullptr; });
    overHis(s, 2, "bars 9 to 10", [&] { return verse().start == 32; }, [&] { return verse().start == 0 && verse().end == 8; });
    overHis(s, 3, "Bridge", [&] { return verse().name == "Bridge"; }, [&] { return verse().name == "Verse"; });

    SongWorld t;
    t.run("[{'kind':'tempo.set','bpm':174}]");
    t.cubase.bpm = 90;
    t.his();
    overHis(t, 1, "90 BPM", [&] { return t.cubase.bpm == 90; }, [&] { return t.cubase.bpm == 120; });
}

std::string wordsOf(const Json& j) { return j.dump(); }

void notesOfHis()
{
    SongWorld s;                                            // written: one of three stays, then it goes too
    s.cubase.addTrack(C::kMidi, "Keys");
    const uint64_t part = s.cubase.addPart(s.cubase.track("Keys")->handle, 0, 16, "Verse");
    const std::string in = "'part':'" + host::partId(part) + "'";
    s.run("[{'kind':'notes.write'," + in + ",'notes':[[60,1,1,1,100],[62,1,2,1,100],[64,1,3,1,100]]}]");
    s.cubase.edit("His", [](C& c) { std::next(c.tracks[0].parts.begin()->second.notes.begin())->second.velocity = 30; });
    const Json as = overHis(s, 1, "D3, bar 1 beat 2, 1 beats long, velocity 30", [&] { return s.cubase.part(part)->notes.size() == 1; }, [&] { return s.cubase.part(part)->notes.empty(); });
    CHECK(wordsOf(as) == "{\"notes\":[[62,1,2,1,30]]}");
    s.w.finish();
    s.run("[{'kind':'notes.write'," + in + "," + as.dump().substr(1) + "]");       // and it is there again
    CHECK(s.cubase.part(part)->notes.size() == 1 && s.cubase.part(part)->notes.begin()->second.velocity == 30);

    SongWorld n;                                            // changed: he has changed one more and deleted one
    n.cubase.addTrack(C::kMidi, "Keys");
    const uint64_t verse = n.cubase.addPart(n.cubase.track("Keys")->handle, 0, 16, "Verse");
    for (int i = 0; i < 3; ++i) n.cubase.addNote(verse, { (double)i, 1, 36 + i, 100, 0 });
    n.run("[{'kind':'notes.change','part':'" + host::partId(verse) + "','velocity':50}]");
    n.cubase.edit("His", [](C& c) {
        auto& all = c.tracks[0].parts.begin()->second.notes;
        all.begin()->second.velocity = 77;
        all.erase(std::prev(all.end()));
    });
    overHis(n, 1, "velocity 77", [&] { return n.cubase.part(verse)->notes.begin()->second.velocity == 77; },
            [&] { return n.cubase.part(verse)->notes.size() == 2 && n.cubase.part(verse)->notes.begin()->second.velocity == 100; });

    const char* const kSteps[] = { "{'kind':'notes.change',%,'transpose':12}", "{'kind':'notes.delete',%,'lowest':38}", "{'kind':'notes.write',%,'notes':[[60,2,1,1,100]]}",
                                   "{'kind':'controllers.write',%,'controller':1,'points':[[1,1,20]]}" };
    for (const std::string step : kSteps) {                 // the part has got shared copies since
        SongWorld c;
        c.cubase.addTrack(C::kMidi, "Bass");
        const uint64_t line = c.cubase.addPart(c.cubase.track("Bass")->handle, 0, 16, "Line");
        for (int i = 0; i < 3; ++i) c.cubase.addNote(line, { (double)i, 1, 36 + i, 100, 0 });
        c.run("[" + std::string(step).replace(step.find('%'), 1, "'part':'" + host::partId(line) + "'") + "]");
        c.cubase.edit("His", [](C& x) { x.tracks[0].parts.begin()->second.copies = { Answer::Yes, 2 }; });
        c.w.finish();
        c.w.desk->putBack(1);
        c.w.run();
        CHECK((*c.w.desk->backResult("r1"))["held_back"].items().size() == 1);
        c.w.desk->goBack(kStudio, "r1", { true, {} });
        c.w.run();
        CHECK((*c.w.desk->backResult("r1"))["state"].str() == "put_back" && c.cubase.part(line)->notes.size() == 3 && c.cubase.part(line)->controllers.empty());
    }
}

void curvesOfHis()
{
    SongWorld s;
    const uint64_t vox = s.cubase.addTrack(C::kAudio, "Vox");
    s.run("[{'kind':'automation.write','track':'" + s.track("Vox") + "','value':'pan','points':[[1,1,0],[3,1,50]]}]");
    s.cubase.edit("His", [](C& c) { c.tracks[0].curves[0].points[0].value = 0.25; });
    const size_t points = s.cubase.track(vox)->curves[0].points.size();
    const Json as = overHis(s, 1, "L50 rising to R50 falling to C", [&] { return s.cubase.track(vox)->curves[0].points.size() == points; }, [&] { return s.cubase.track(vox)->curves.empty() || s.cubase.track(vox)->curves[0].points.empty(); });
    CHECK(as["points"].items()[0].items()[2].numberOr(0) == -50 && as["from"].items()[0].intOr(0) == 1);

    SongWorld k;
    k.cubase.addTrack(C::kMidi, "Keys");
    const uint64_t part = k.cubase.addPart(k.cubase.track("Keys")->handle, 0, 16, "Line");
    k.run("[{'kind':'controllers.write','part':'" + host::partId(part) + "','controller':1,'points':[[2,1,20],[3,1,90]]}]");
    k.cubase.edit("His", [](C& c) { c.tracks[0].parts.begin()->second.controllers.pop_back(); });
    const Json wheel = overHis(k, 1, "20", [&] { return k.cubase.part(part)->controllers.size() == 1; }, [&] { return k.cubase.part(part)->controllers.empty(); });
    CHECK(wheel["points"].items()[0].items()[0].intOr(0) == 2 && wheel["points"].items()[0].items()[2].intOr(0) == 20);
}

void plugInsOfHis()
{
    ChainWorld s;                                           // he has turned a knob of the new instrument
    const uint64_t t = s.instrument("Lead", "Retrologue", "his patch", "Dark");
    const std::string lead = "'track':'" + s.track("Lead") + "'";
    s.run("[{'kind':'instrument.set'," + lead + ",'instrument':'Vital'}]");
    const std::string his = ChainWorld::vital("Init", 99);
    s.cubase.device(t)->state = his;
    const Json as = overHis(s, 1, "Vital with other settings", [&] { return s.cubase.device(t)->state == his; }, [&] { return s.cubase.device(t)->name == "Retrologue" && s.cubase.device(t)->state == "his patch"; });
    CHECK(as["instrument"].str() == "Vital" && as["sound"].str().starts_with("k-"));
    s.w.finish();
    s.run("[{'kind':'instrument.set'," + lead + "," + as.dump().substr(1) + "]");      // his work of an hour is not lost
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.device(t)->name == "Vital" && s.cubase.device(t)->state == his);

    ChainWorld o;                                           // a third one
    const uint64_t u = o.instrument("Lead", "Vital", ChainWorld::vital("Mine", 33), "Mine");
    o.cubase.addInsert(u, 2, "Comp");
    o.run("[{'kind':'insert.remove','plugin':'" + o.pluginIdOf(u, 2) + "'}]");
    o.cubase.addInsert(u, 2, "Plain EQ");
    const Json eq = overHis(o, 1, "Plain EQ", [&] { return o.cubase.device(u, 2)->name == "Plain EQ"; }, [&] { return o.cubase.device(u, 2)->name == "Comp"; });
    CHECK(eq["effect"].str() == "Plain EQ" && eq["slot"].intOr(0) == 3);

    ChainWorld w;                                           // another sound, and he has worked on it
    const std::string mine = ChainWorld::vital("Mine", 33), worked = ChainWorld::vital("Glass", 12);
    const uint64_t v = w.instrument("Lead", "Vital", mine, "Mine");
    w.run("[{'kind':'sound.set','track':'" + w.track("Lead") + "','sound':'" + w.soundIdOf("Glass") + "'}]");
    w.cubase.device(v)->state = worked;
    const Json kept = overHis(w, 1, "Vital with other settings, preset Glass", [&] { return w.cubase.device(v)->state == worked; }, [&] { return w.cubase.device(v)->state == mine; });
    w.w.finish();
    w.run("[{'kind':'sound.set','track':'" + w.track("Lead") + "'," + kept.dump().substr(1) + "]");
    CHECK(w.w.windowState() == TaskState::Done && w.cubase.device(v)->state == worked);
    w.cubase.addInsert(v, 0, "Comp");
    CHECK(w.refused("[{'kind':'sound.set','plugin':'" + w.pluginIdOf(v, 0) + "'," + kept.dump().substr(1) + "]").starts_with("other_plugin: "));

    ChainWorld p;
    const uint64_t synth = p.cubase.addTrack(C::kInstrument, "Synth");
    p.cubase.addInstrument(synth, "Vital", 0.25);
    p.run("[{'kind':'parameter.set','plugin':'" + host::pluginsOf(synth).instrument->id + "','parameter':7,'to':'60'}]");
    p.cubase.devices[0].value = 0.4;
    overHis(p, 1, "40 %", [&] { return p.cubase.devices[0].value == 0.4; }, [&] { return p.cubase.devices[0].value == 0.25; });
}

// Which slot, where to, how much.
void theChain()
{
    ChainWorld s;
    const uint64_t vox = s.cubase.addTrack(C::kAudio, "Vox");
    s.cubase.addInsert(vox, 0, "EQ");
    s.cubase.addInsert(vox, 1, "Comp");
    s.cubase.addInsert(vox, 3, "Verb");
    s.run("[{'kind':'insert.move','plugin':'" + s.pluginIdOf(vox, 1) + "','slot':1}]");
    s.cubase.device(vox, 0)->slot = 5;                      // he drags it further, and the reverb away
    s.cubase.device(vox, 3)->slot = 8;
    overHis(s, 1, "Insert 6", [&] { return s.cubase.device(vox, 5)->name == "Comp"; }, [&] { return s.cubase.device(vox, 8) && s.cubase.device(vox, 8)->name == "Verb" && !s.cubase.device(vox, 5); });

    ChainWorld r;
    const uint64_t a = r.cubase.addTrack(C::kAudio, "Vox"), hall = r.cubase.addTrack(C::kFx, "Hall");
    r.cubase.addTrack(C::kGroup, "Voices");
    r.cubase.addTrack(C::kGroup, "Choir");
    r.cubase.channel(a).sends[4] = { true, false, -3, 6.02, "", { host::Destination::Kind::Fx, "Hall", hall, 0 } };
    r.run("[{'kind':'output.set','track':'" + r.track("Vox") + "','to':'Voices'},{'kind':'send.set','track':'" + r.track("Vox") + "','send':5,'level':'-6 dB'}]");
    r.cubase.channel(a).output = { host::Destination::Kind::Group, "Choir", r.cubase.track("Choir")->handle, 0 };
    r.cubase.channel(a).sends[4].level = -20;
    overHis(r, 1, "Choir", [&] { return r.cubase.channel(a).output.name == "Choir"; }, [&] { return r.cubase.channel(a).output.name == "Stereo Out"; });
    overHis(r, 2, "Hall, -20.00 dB", [&] { return r.cubase.channel(a).sends[4].level == -20; }, [&] { return r.cubase.channel(a).sends[4].level == -3; });

    ChainWorld m;
    const uint64_t keys = m.cubase.addTrack(C::kMidi, "Keys");
    m.cubase.channel(keys).midiPort = 1;
    m.run("[{'kind':'midi_out.set','track':'" + m.track("Keys") + "','channel':5}]");
    m.cubase.channel(keys).midiChannel = 7;
    overHis(m, 1, "Keyboard DAW, channel 7", [&] { return m.cubase.channel(keys).midiChannel == 7; }, [&] { return m.cubase.channel(keys).midiChannel == 1; });
}

} // namespace

void agreedTests()
{
    theFader();
    notWatched();
    theOthers();
    aRowOfHis();
    tracksAndParts();
    oldAndNewValues();
    notesOfHis();
    curvesOfHis();
    plugInsOfHis();
    theChain();
}
