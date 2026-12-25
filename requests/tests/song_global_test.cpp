// Tempo and time signature changes, chords, markers and arranger sections: from the client's JSON into the made-up Cubase and back.
#include <cmath>

#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;
using C = host::FakeCubase;

namespace {

bool near(double a, double b) { return std::fabs(a - b) < 1e-4; }

// The points as "0:120 32:124 48:90/"; / = a ramp to it.
std::string tempo(const C& c)
{
    if (c.fixedTempo) return "fixed " + std::to_string((int)c.bpm);
    std::string s;
    for (const auto& p : c.tempo) {
        char text[48];
        snprintf(text, sizeof text, "%s%.4g:%.4g%s", s.empty() ? "" : " ", p.at, p.bpm, p.ramp ? "/" : "");
        s += text;
    }
    return s;
}
std::string signatures(const C& c)
{
    std::string s;
    for (const auto& [bar, x] : c.signatures) s += (s.empty() ? "" : " ") + std::to_string(bar) + ":" + std::to_string(x.first) + "/" + std::to_string(x.second);
    return s;
}
std::string chords(const C& c)
{
    std::string s;
    for (const auto& x : c.chords) s += (s.empty() ? "" : " ") + std::to_string((int)x.at) + ":" + std::to_string(x.root) + (x.notes == 0x44 ? "m" : x.notes ? "" : "-");
    return s;
}
std::string markers(const C& c)
{
    std::string s;
    for (const auto& m : c.markers) s += (s.empty() ? "" : ", ") + std::to_string(m.number) + (m.end > m.start ? "c " : " ") + m.name + " " + std::to_string((int)m.start) + (m.end > m.start ? "-" + std::to_string((int)m.end) : "");
    return s;
}
std::string sections(const C& c)
{
    std::string s;
    for (const auto& x : c.sections) s += (s.empty() ? "" : ", ") + x.name + " " + std::to_string((int)x.start) + "-" + std::to_string((int)x.end);
    return s;
}

// Runs the steps, puts them back with Cubase's Undo, and again step by step with something of his on top.
template <class Prepare, class Shown>
void bothWays(const std::string& steps, Prepare prepare, Shown shown, const std::string& wanted)
{
    for (bool byHand : { false, true }) {
        SongWorld s;
        prepare(s.cubase);
        const std::string was = shown(s.cubase);
        const size_t rows = s.cubase.rows.size();
        s.run(steps);
        CHECK(s.w.windowState() == TaskState::Done && s.result()["state"].str() == "done");
        CHECK(shown(s.cubase) == wanted);
        if (shown(s.cubase) != wanted) printf("  %s\n  is %s\n", steps.c_str(), shown(s.cubase).c_str());
        CHECK(s.cubase.rows.size() == rows + 1);
        for (int i = 0; i < 3; ++i) s.later();
        CHECK(s.result()["state"].str() == "done");
        if (byHand) s.his();
        s.putBack();
        CHECK(s.result()["state"].str() == "put_back");
        if (s.result()["state"].str() != "put_back") printf("  %s\n", s.result().dump().c_str());
        CHECK(shown(s.cubase) == was);
        if (shown(s.cubase) != was) printf("  back is %s\n", shown(s.cubase).c_str());
        s.later();
        CHECK(s.result()["state"].str() == "put_back");
    }
}
const auto nothing = [](C&) {};
const auto trackOn = [](C& c) { c.fixedTempo = false, c.tempo = { { 0, 120 }, { 64, 100 }, { 96, 140, true } }; };

void tempos()
{
    // the Tempo track is off: it goes on, and off again with the round
    bothWays("[{'kind':'tempo.set','by':4,'bar':33,'bars':8}]", [](C& c) { c.bpm = 90, c.tempo = { { 0, 77 }, { 8, 66 } }; }, tempo, "0:90 128:94 160:90");
    bothWays("[{'kind':'tempo.set','bpm':70,'bar':99,'bars':2,'ramp':true}]", nothing, tempo, "0:120 392:120 400:70/");
    bothWays("[{'kind':'tempo.set','bpm':150,'bar':9}]", trackOn, tempo, "0:120 32:150 64:100 96:140/");
    bothWays("[{'kind':'tempo.set','by':-10}]", trackOn, tempo, "0:110 64:90 96:130/");
    bothWays("[{'kind':'tempo.set','bpm':130}]", trackOn, tempo, "0:130");
    bothWays("[{'kind':'tempo.set','by':10,'bar':21,'bars':2}]", trackOn, tempo, "0:120 64:100 80:120/ 80:130 88:140/ 88:130 96:140/");
    bothWays("[{'kind':'tempo.write','points':[[9,1,120],[13,1,120,'ramp'],[17,1,90]]}]", nothing, tempo, "0:120 48:120 64:90/");
    bothWays("[{'kind':'tempo.write','from':[17,1],'to':[26,1]}]", trackOn, tempo, "0:120 100:140");
    bothWays("[{'kind':'tempo.write','points':[[5,1,100,'ramp']],'to':[9,1]}]", nothing, tempo, "0:120 16:100 32:120/");
    // two that meet, and the second one over the first
    bothWays("[{'kind':'tempo.set','bpm':100,'bar':5,'bars':8},{'kind':'tempo.set','bpm':80,'bar':9,'bars':8}]", nothing, tempo, "0:120 16:100 32:80 64:120");
    bothWays("[{'kind':'tempo.set','bpm':100,'bar':5},{'kind':'tempo.set','bpm':90,'bar':5},{'kind':'tempo.set','bpm':100,'bar':5}]", nothing, tempo, "0:120 16:100");

    SongWorld s;
    s.run("[{'kind':'tempo.set','by':4,'bar':33,'bars':8}]");
    const Json step = s.step(0);
    CHECK(s.w.shown.steps[0].title == "Tempo, bars 33 to 40" && step["old"].str() == "120 BPM" && step["wanted"].str() == "124 BPM" && step["note"].str() == "Tempo track switched on");
    CHECK(step["new_curve"].dump() == "{\"from\":[33,1],\"to\":[41,1],\"points\":[[33,1,124]]}");
    s.w.finish();
    // what a result says was there can be written back
    s.run("[{'kind':'tempo.write','points':[[1,1,90],[33,1,95,'ramp'],[37,1,130]],'to':[90,1]}]");
    std::string old = s.step(0)["old_curve"].dump();
    std::replace(old.begin(), old.end(), '"', '\'');
    s.w.finish();
    s.run("[{'kind':'tempo.write'," + old.substr(1) + "]");
    CHECK(tempo(s.cubase) == "0:120 128:124 160:120 356:120");          // the point where the first one ended stays: it may be his
    s.w.finish();

    // He sets another tempo elsewhere: nobody's business. In the stretch: he is asked.
    s.run("[{'kind':'tempo.set','bpm':150,'bar':50,'bars':2}]");
    s.cubase.tempo.push_back({ 380, 99 });
    s.his();
    s.putBack();
    CHECK(s.result()["state"].str() == "put_back" && tempo(s.cubase) == "0:120 128:124 160:120 356:120 380:99");
    s.run("[{'kind':'tempo.set','bpm':150,'bar':50,'bars':2}]");
    CHECK(near(s.cubase.tempo[3].at, 196));
    s.cubase.tempo[3].bpm = 151;
    s.his();
    s.putBack();
    CHECK(s.step(0)["why"].str() == "The tempo was changed." && s.step(0)["now"].str() == "151 BPM then 120 BPM" && s.cubase.tempo[3].bpm == 151);
}

void refusals()
{
    SongWorld s;
    CHECK(s.refused("[{'kind':'tempo.set','bar':5}]").starts_with("bad_step") && s.refused("[{'kind':'tempo.set','bpm':100,'by':3}]").starts_with("bad_step"));
    CHECK(s.refused("[{'kind':'tempo.set','bpm':100,'bars':5}]").starts_with("bad_step") && s.refused("[{'kind':'tempo.set','bpm':100,'bar':5,'ramp':true}]").starts_with("bad_step"));
    CHECK(s.refused("[{'kind':'tempo.set','bpm':100,'bar':101}]") == "out_of_range: The project goes from bar 1 to bar 100.");
    CHECK(s.refused("[{'kind':'tempo.set','bpm':100,'bar':100,'bars':2}]").starts_with("out_of_range") && s.refused("[{'kind':'tempo.set','bpm':100,'bar':100,'bars':1}]") == "taken");
    CHECK(s.refused("[{'kind':'tempo.set','by':300,'bar':5}]").starts_with("bad_value") && s.refused("[{'kind':'tempo.set','bpm':120,'bar':5,'bars':1}]").starts_with("no_change"));
    CHECK(s.refused("[{'kind':'tempo.write','points':[[9,1,120,'ramp']]}]").starts_with("bad_point") && s.refused("[{'kind':'tempo.write','points':[[9,1,400]]}]") == "bad_point: Point 1 has a value that is none here: A tempo goes from 1 to 360 BPM.");
    CHECK(s.refused("[{'kind':'signature.set','signature':'7/8','bars':1}]").starts_with("bad_step") && s.refused("[{'kind':'signature.set','signature':'7/8','bar':0}]").starts_with("out_of_range"));
    CHECK(s.refused("[{'kind':'chords.write','chords':[[9,1,'Hm']]}]").starts_with("bad_chord: Chord 1: \"Hm\"") && s.refused("[{'kind':'chords.write'}]").starts_with("bad_step"));
    CHECK(s.refused("[{'kind':'chords.write','chords':[[9,1,'C'],[9,1,'F']]}]").starts_with("bad_step") && s.refused("[{'kind':'chords.write','from':[1,1],'to':[5,1]}]").starts_with("no_change"));
    CHECK(s.refused("[{'kind':'chords.write','chords':[[101,1,'C']]}]").starts_with("out_of_range"));
    CHECK(s.refused("[{'kind':'marker.change','marker':1,'bar':3}]").starts_with("no_such_marker") && s.refused("[{'kind':'marker.create','bar':101}]").starts_with("out_of_range"));
    CHECK(s.refused("[{'kind':'arranger.delete','section':1}]").starts_with("no_such_section") && s.refused("[{'kind':'arranger.create','name':'A','bar':99,'bars':3}]").starts_with("out_of_range"));
    CHECK(s.cubase.rows.empty());
    s.cubase.noGlobal = true;
    host::start(host::table());
    CHECK(s.refused("[{'kind':'tempo.set','bpm':100}]").starts_with("unavailable") && s.refused("[{'kind':'marker.create','bar':1}]").starts_with("unavailable") && s.refused("[{'kind':'chords.write','chords':[[1,1,'C']]}]").starts_with("unavailable"));
}

void timeSignatures()
{
    const auto two = [](C& c) { c.signatures[33] = { 3, 4 }; };
    bothWays("[{'kind':'signature.set','signature':'7/8','bar':17,'bars':1}]", two, signatures, "1:4/4 17:7/8 18:4/4 33:3/4");
    bothWays("[{'kind':'signature.set','signature':'6/8','bar':17}]", two, signatures, "1:4/4 17:6/8 33:3/4");
    bothWays("[{'kind':'signature.set','signature':'3/4'}]", two, signatures, "1:3/4");
    bothWays("[{'kind':'signature.set','signature':'4/4','bar':33}]", two, signatures, "1:4/4");
    bothWays("[{'kind':'signature.set','signature':'5/4','bar':5,'bars':4},{'kind':'signature.set','signature':'2/4','bar':7,'bars':1}]", nothing, signatures, "1:4/4 5:5/4 7:2/4 8:5/4 9:4/4");

    // The bars of the later steps are the ones after it, and those of the earlier ones the ones before it.
    SongWorld s;
    s.cubase.addTrack(C::kMidi, "Keys");
    const std::string part = "{'kind':'part.create','track':'" + s.track("Keys") + "',";
    s.run("[" + part + "'bar':3,'bars':1},{'kind':'signature.set','signature':'7/8','bar':2,'bars':1},{'kind':'marker.create','name':'B','bar':3}," + part + "'bar':4,'bars':2}]");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.rows.size() == 1);
    std::vector<double> starts;
    for (const auto& [id, p] : s.cubase.track("Keys")->parts) starts.push_back(p.start);
    std::sort(starts.begin(), starts.end());
    CHECK(starts.size() == 2 && near(starts[0], 8) && near(starts[1], 11.5) && near(s.cubase.markers.at(0).start, 7.5));
    s.putBack();
    CHECK(s.result()["state"].str() == "put_back" && signatures(s.cubase) == "1:4/4" && s.cubase.track("Keys")->parts.empty());
    // the last bar is another one then
    CHECK(s.refused("[{'kind':'signature.set','signature':'8/4'}," + part + "'bar':51,'bars':1}]") .starts_with("out_of_range: The project goes from bar 1 to bar 50."));
    CHECK(s.refused("[{'kind':'signature.set','signature':'2/4'}," + part + "'bar':200,'bars':1}]") == "taken");

    // He changes one while the window waits: then the bars of the others are not certain any more.
    SongWorld t;
    t.propose("[{'kind':'signature.set','signature':'7/8','bar':17,'bars':1},{'kind':'marker.create','name':'B','bar':30}]");
    t.cubase.signatures[25] = { 3, 4 };
    t.w.click();
    CHECK(t.w.windowState() == TaskState::Refused && t.cubase.markers.empty() && t.result()["why"].str() == "The project has changed since the step was checked: the time signature is 4/4 and 3/4 now." && !t.step(1).has("marker"));
}

void chordTrack()
{
    const std::string four = "{'kind':'chords.write','chords':[[9,1,'Am'],[10,1,'F'],[11,1,'C'],[12,1,'G']]}";
    bothWays("[" + four + "]", nothing, chords, "32:9m 36:5 40:0 44:7");
    const auto some = [](C& c) { c.chords = { { 0, 0, 0, 0x48 }, { 44, 2, 2, 0x44 }, { 60, 5, 5, 0x48 } }; };
    bothWays("[" + four + "]", some, chords, "0:0 32:9m 36:5 40:0 44:7 60:5");
    bothWays("[{'kind':'chords.write','chords':[[3,1,'Am']],'to':[5,1]}]", some, chords, "0:0 8:9m 16:0 44:2m 60:5");
    bothWays("[{'kind':'chords.write','from':[10,1],'to':[14,1]}]", some, chords, "0:0 52:2m 60:5");
    bothWays("[{'kind':'chords.write','chords':[[12,1,'N.C.']]}]", some, chords, "0:0 44:0- 60:5");

    // Chords and then notes are one row; the track that follows is named, and gets its notes back.
    for (bool byHand : { false, true }) {
        SongWorld s;
        const uint64_t bass = s.cubase.addTrack(C::kMidi, "Bass"), keys = s.cubase.addTrack(C::kMidi, "Keys");
        const uint64_t line = s.cubase.addPart(bass, 0, 64, "Line");
        const uint64_t note = s.cubase.addNote(line, { 32, 1, 36, 100, 0 });
        s.cubase.addPart(keys, 0, 64, "Part");
        s.cubase.track(bass)->follow = 1;
        const auto pitch = [&] { return s.cubase.track("Bass")->parts.begin()->second.notes.at(note).pitch; };
        s.run("[" + four + ",{'kind':'part.create','track':'" + s.track("Keys") + "','bar':20,'bars':1,'as':'$p'},{'kind':'notes.write','part':'$p','notes':[[40,20,1,1,100]]}]");
        CHECK(s.w.windowState() == TaskState::Done && s.cubase.rows.size() == 1 && pitch() == 45);
        CHECK(s.w.shown.steps[0].title == "Chords, from bar 9" && s.step(0)["wanted"].str() == "Am, F, C and G" && s.step(0)["note"].str() == "Follow the Chord track: Bass");
        CHECK(s.step(0)["changed_tracks"].dump() == "[{\"track\":\"" + s.track("Bass") + "\",\"name\":\"Bass\"}]");
        if (byHand) s.his();
        s.putBack();
        CHECK(s.result()["state"].str() == "put_back" && pitch() == 36 && s.cubase.chords.empty() && !s.step(0).has("now"));
    }
    {
        SongWorld s;                        // Cubase gives other notes than there were: said
        const uint64_t bass = s.cubase.addTrack(C::kMidi, "Bass");
        s.cubase.addNote(s.cubase.addPart(bass, 0, 64, "Line"), { 32, 1, 36, 100, 0 });
        s.cubase.track(bass)->follow = 1;
        s.run("[" + four + "]");
        s.cubase.followsLoosely = true;
        s.his();
        s.putBack();
        CHECK(s.result()["state"].str() == "put_back" && s.step(0)["why"].str() == "the notes of Bass did not come back");
    }
    {
        SongWorld s;                        // he has put another chord into it since
        s.run("[" + four + "]");
        s.cubase.chords[1].root = s.cubase.chords[1].bass = 2;
        s.his();
        s.putBack();
        CHECK(s.step(0)["state"].str() == "changed_since" && s.step(0)["why"].str() == "The Chord track was changed." && s.step(0)["now"].str() == "Am, D, C and G" && s.cubase.chords.size() == 4);
    }
    {
        SongWorld s;
        s.cubase.chordsLocked = true;
        s.run("[" + four + ",{'kind':'marker.create','name':'A','bar':1}]");
        CHECK(s.cubase.chords.empty() && s.cubase.markers.empty() && s.cubase.rows.empty() && s.step(0)["why"].str().find("locked") != std::string::npos);
    }
}

void markerSteps()
{
    const auto some = [](C& c) { c.markers = { { 0, 0, 1, "Intro" }, { 32, 32, 2, "Verse" }, { 32, 64, 1, "Loop" } }; };
    bothWays("[{'kind':'marker.create','name':'Chorus','bar':17},{'kind':'marker.create','name':'All','bar':17,'bars':8}]", some, markers, "1 Intro 0, 2 Verse 32, 1c Loop 32-64, 3 Chorus 64, 2c All 64-96");
    bothWays("[{'kind':'marker.change','marker':2,'bar':5},{'kind':'marker.change','marker':1,'cycle':true,'name':'Ring','bars':4}]", some, markers, "1 Intro 0, 2 Verse 16, 1c Ring 32-48");
    bothWays("[{'kind':'marker.delete','marker':1},{'kind':'marker.delete','marker':1,'cycle':true}]", some, markers, "2 Verse 32");

    SongWorld s;
    some(s.cubase);
    s.run("[{'kind':'marker.create','name':'Chorus','bar':17}]");
    CHECK(s.w.shown.steps[0].title == "Marker \"Chorus\"" && s.step(0)["marker"].intOr(0) == 3 && s.step(0)["wanted"].str() == "Chorus, bar 17");
    s.cubase.markers.back().name = "Hook";
    s.his();
    s.putBack();
    CHECK(s.step(0)["why"].str() == "The marker 3 was changed." && s.step(0)["now"].str() == "Hook, bar 17" && s.cubase.markers.size() == 4);
    CHECK(s.refused("[{'kind':'marker.delete','marker':2},{'kind':'marker.change','marker':2,'bar':3}]").starts_with("twice"));
    CHECK(s.refused("[{'kind':'marker.change','marker':2,'bars':3}]").starts_with("bad_step") && s.refused("[{'kind':'marker.change','marker':2,'name':'Verse'}]").starts_with("no_change"));
    // it is gone while the window waits
    s.propose("[{'kind':'marker.delete','marker':2}]");
    std::erase_if(s.cubase.markers, [](const auto& m) { return m.name == "Verse"; });
    s.w.click();
    CHECK(s.w.windowState() == TaskState::Refused && s.cubase.markers.size() == 3);
}

void arrangerSteps()
{
    const auto some = [](C& c) {
        c.sections = { { 0, 32, "Intro" }, { 32, 64, "Verse" }, { 64, 96, "Chorus" } };
        c.chains = { { "Arranger Chain 1", true, { 0, 1, 2, 1, 2 } } };
    };
    bothWays("[{'kind':'arranger.create','name':'Intro','bar':1,'bars':4},{'kind':'arranger.create','name':'Verse','bar':5,'bars':8},{'kind':'arranger.create','name':'Verse','bar':21,'bars':8}]", nothing, sections,
             "Intro 0-16, Verse 16-48, Verse 80-112");
    bothWays("[{'kind':'arranger.change','section':2,'name':'Bridge','bars':4},{'kind':'arranger.change','section':1,'bar':41}]", some, sections, "Bridge 32-48, Chorus 64-96, Intro 160-192");

    for (bool byHand : { false, true }) {
        SongWorld s;
        some(s.cubase);
        s.run("[{'kind':'arranger.delete','section':2}]");
        CHECK(sections(s.cubase) == "Intro 0-32, Chorus 64-96" && s.cubase.chains[0].plays == std::vector<int>({ 0, 1, 1 }) && s.step(0)["note"].str() == "In the arranger chain \"Arranger Chain 1\"");
        if (byHand) s.his();
        s.putBack();
        CHECK(sections(s.cubase) == "Intro 0-32, Verse 32-64, Chorus 64-96");
        CHECK(byHand ? s.step(0)["why"].str() == "it is not in the arranger chain \"Arranger Chain 1\" any more" : s.cubase.chains[0].plays.size() == 5);
    }
}

// He renames it while the window waits: then it is not the one that was shown.
void renamedMeanwhile()
{
    SongWorld s;
    s.cubase.markers = { { 32, 32, 2, "Verse" } };
    s.cubase.sections = { { 0, 32, "Intro" } };
    s.propose("[{'kind':'marker.delete','marker':2}]");
    s.cubase.markers[0].name = "Hook";
    s.w.click();
    CHECK(s.w.windowState() == TaskState::Refused && markers(s.cubase) == "2 Hook 32" && s.cubase.rows.empty());
    CHECK(s.result()["why"].str() == "The project has changed since the step was checked: the marker 2 is Hook, bar 9 now.");
    s.w.finish();
    s.propose("[{'kind':'arranger.change','section':1,'bar':9}]");
    s.cubase.sections[0].name = "Start";
    s.w.click();
    CHECK(s.w.windowState() == TaskState::Refused && sections(s.cubase) == "Start 0-32" && s.cubase.rows.empty());
    CHECK(s.result()["reason"].str() == "changed_after_shown" && s.result()["why"].str().ends_with("is Start, bars 1 to 8 now."));
}

// He deletes the one the task made, and has another one of the same name: that one stays.
void sameName()
{
    SongWorld s;
    s.cubase.sections = { { 0, 32, "Verse" } };
    s.run("[{'kind':'arranger.create','name':'Verse','bar':17,'bars':8}]");
    s.his();
    std::erase_if(s.cubase.sections, [](const auto& x) { return x.start > 1; });
    s.later();
    CHECK(s.result()["state"].str() == "put_back" && sections(s.cubase) == "Verse 0-32");
}

// He goes to another project and comes back, and then the round goes back.
void otherProject()
{
    SongWorld s;
    const uint64_t song = s.cubase.key, bass = s.cubase.addTrack(C::kMidi, "Bass");
    s.cubase.addNote(s.cubase.addPart(bass, 0, 64, "Line"), { 32, 1, 36, 100, 0 });
    s.cubase.track(bass)->follow = 1;
    s.run("[{'kind':'tempo.set','bpm':100,'bar':5},{'kind':'chords.write','chords':[[1,1,'G']]},{'kind':'marker.create','name':'A','bar':2}]");
    const auto settle = [&] {
        s.w.due = std::max(s.w.due, 0);
        s.w.run();
        s.w.now += 1000;
    };
    s.cubase.openProject("Other");
    settle();
    CHECK(tempo(s.cubase) == "fixed 120" && s.cubase.chords.empty() && s.result()["belongs_to"].str() == "Song");
    s.cubase.switchTo(song);
    settle();
    CHECK(tempo(s.cubase) == "0:120 16:100" && s.result()["state"].str() == "done");
    s.his();
    s.putBack();
    CHECK(s.result()["state"].str() == "put_back" && tempo(s.cubase) == "fixed 120" && s.cubase.chords.empty() && s.cubase.markers.empty() && !s.step(1).has("why"));
}

// It goes back, he does it again and changes it, before anyone has looked: it is ours, and in the project.
void redoneAndChanged()
{
    for (bool byHand : { false, true })             // he undoes it himself, or the round goes back
        for (bool over : { false, true }) {
            SongWorld s;
            s.cubase.markers = { { 32, 32, 9, "Verse" } };
            s.run("[{'kind':'chords.write','chords':[[1,1,'C'],[3,1,'F']]},{'kind':'marker.change','marker':9,'name':'Hook'},{'kind':'tempo.set','bpm':100,'bar':5}]");
            if (byHand) s.cubase.undo(), s.later();
            else s.putBack();
            CHECK(s.cubase.chords.empty() && s.result()["state"].str() == "put_back");
            s.cubase.redo();
            s.cubase.chords[1].at = 10;
            s.cubase.markers[0].name = "Refrain";
            s.cubase.tempo[1].bpm = 101;
            s.his();
            s.later();
            for (size_t i = 0; i < 3; ++i) CHECK(s.stepState(i) != "put_back");
            s.w.finish();
            const Json j = *s.w.desk->history("r1", false);
            CHECK(j["state"].str() != "put_back");
            if (over) {
                Agreed all;
                all.everything = true;
                s.w.desk->goBack(kStudio, "r1", all);
                s.w.run();
                CHECK(s.cubase.chords.empty() && markers(s.cubase) == "9 Verse 32" && tempo(s.cubase) == "fixed 120");
            } else {
                s.putBack();
                CHECK(s.stepState(0) == "changed_since" && s.stepState(1) == "changed_since" && s.stepState(2) == "changed_since" && s.cubase.chords.size() == 2);
            }
        }
    // One that went back by a row of its own stays back, whatever he puts there.
    SongWorld s;
    s.run("[{'kind':'chords.write','chords':[[1,1,'C'],[3,1,'F']]}]");
    s.his();
    s.putBack();
    s.cubase.chords = { { 4, 2, 2, 0x44 } };
    s.his();
    s.later();
    CHECK(s.stepState(0) == "put_back" && s.cubase.chords.size() == 1);
}

// He undoes the row himself, and does it again.
void byHimself()
{
    SongWorld s;
    s.cubase.markers = { { 32, 32, 9, "Verse" } };
    s.run("[{'kind':'tempo.set','bpm':100,'bar':5},{'kind':'chords.write','chords':[[1,1,'C']]},{'kind':'marker.change','marker':9,'name':'Hook'}]");
    CHECK(s.cubase.rows.size() == 1);
    s.cubase.undo();
    s.later();
    CHECK(tempo(s.cubase) == "fixed 120" && s.result()["state"].str() == "put_back");
    s.cubase.redo();
    s.later();
    CHECK(tempo(s.cubase) == "0:120 16:100" && s.result()["state"].str() == "done");
    s.putBack();
    CHECK(tempo(s.cubase) == "fixed 120" && s.cubase.chords.empty() && markers(s.cubase) == "9 Verse 32");
    // Again, and he changes the chord and the marker: what went back once is ours again all the same.
    s.cubase.redo();
    s.later();
    CHECK(s.result()["state"].str() == "not_put_back" && s.cubase.chords.size() == 1);
    s.cubase.chords[0].at = 2;
    s.cubase.markers[0].name = "Refrain";
    s.his();
    s.putBack();
    CHECK(s.stepState(0) == "put_back" && s.stepState(1) == "changed_since" && s.stepState(2) == "changed_since" && s.cubase.chords.size() == 1 && markers(s.cubase) == "9 Refrain 32");
}

} // namespace

void songGlobalTests()
{
    tempos();
    refusals();
    timeSignatures();
    chordTrack();
    markerSteps();
    arrangerSteps();
    renamedMeanwhile();
    sameName();
    otherProject();
    redoneAndChanged();
    byHimself();
}
