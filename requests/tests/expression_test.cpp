// expression.write, articulation.set, expression_map.set: done, shown, and taken back by Cubase's Undo and, with something of his on top,
// on their own.
#include <cmath>
#include <filesystem>
#include <fstream>

#include "expression_values.h"
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using Fake = host::FakeCubase;

std::string number(double v)
{
    char text[32];
    snprintf(text, sizeof text, "%.3g", v + 0.0);
    return text;
}

// "Strings" with an instrument and a map; "Line" (bars 5 to 8) has four notes of a bar each, "After" the four bars behind it.
struct Song : SongWorld {
    uint64_t strings, bare, line, after;
    std::vector<uint64_t> n;
    Song()
    {
        strings = cubase.addTrack(Fake::kInstrument, "Strings");
        cubase.addInstrument(strings, "HALion Sonic", 0.5);
        bare = cubase.addTrack(Fake::kMidi, "Bare");
        cubase.maps = { { "BBC Strings", { { "Staccato", "", 0 }, { "Tenuto", "ten.", 0 }, { "Accent", ">", 1, false, "Attack" }, { "Legato", "leg.", 2, true, "Bow" }, { "Pizzicato", "pizz.", 2, true, "Bow" }, { "Dolce", "", 3, true, "Mood" } } },
                        { "Brass", { { "Mute", "", 0, true } } } };
        cubase.track(strings)->map = "BBC Strings";
        line = cubase.addPart(strings, 16, 32, "Line");
        after = cubase.addPart(strings, 32, 48, "After");
        for (int i = 0; i < 4; ++i) n.push_back(cubase.addNote(line, { 16.0 + 4 * i, 4, 60 + i, 90, 0 }));
    }
    std::string on() const { return "'part':'" + host::partId(line) + "'"; }
    std::string track(uint64_t t) const { return "'track':'" + host::trackId(t) + "'"; }
    Fake::Note& note(size_t i) { return cubase.part(line)->notes.at(n[i]); }
    // How each note is played, and what holds in the part and behind it: "V-20>0 s | - | ..", with ">" for a line.
    std::string all(uint64_t part)
    {
        std::string s;
        const std::vector<host::Expression> offered = host::expressionsOf(strings);
        for (const host::Note& note : host::notesOf(part)) {
            const std::optional<host::Played> p = host::played(part, { note.id })[0];
            std::string one;
            for (const host::ExpressionCurve& c : p->curves) {
                const ExpressionValue v = expressionValue(c.key, offered);
                one += v.name.substr(0, c.key.kind == host::ExpressionKind::Instrument ? 1 : 5);
                for (const host::ExpressionPoint& q : simplified(c.points)) one += number(q.at) + ":" + v.json(q.value).dump() + (q.line ? ">" : " ");
            }
            for (const host::Mark& m : p->marks) one += m.name.substr(0, 3) + ' ';
            s += (one.empty() ? "- " : one) + "| ";
        }
        const auto p = host::readPart(part);
        for (const int g : { 2, 3 })
            for (const host::Held& h : host::heldIn(part, g, p->start, p->end))
                if (!h.name.empty() || h.at > p->start + 0.01) s += number(h.at / 4 + 1) + (h.name.empty() ? "none" : h.name.substr(0, 3)) + ' ';
        return s;
    }
    std::string now() { return all(line) + "/ " + all(after) + "/ " + cubase.track(strings)->map; }

    // It comes to `then`, in one row, and both ways of taking it back bring what was there before.
    void goes(const std::string& steps, const std::string& then)
    {
        const std::string was = now();
        run(steps);
        const std::string is = now();
        CHECK(is == then && w.windowState() == TaskState::Done && cubase.rows.size() == 1);
        if (is != then || w.windowState() != TaskState::Done) tell(steps, is);
        later();
        cubase.undo();
        later();
        CHECK(now() == was && w.windowState() == TaskState::PutBack);
        if (now() != was || w.windowState() != TaskState::PutBack) tell(steps, now());
        cubase.redo();
        later();
        CHECK(w.windowState() == TaskState::Done);
        his();
        putBack();
        CHECK(now() == was && w.windowState() == TaskState::PutBack && cubase.rows.size() == 3);
        if (now() != was || w.windowState() != TaskState::PutBack) tell(steps, now());
        later();
        CHECK(w.windowState() == TaskState::PutBack);
        w.finish();
        cubase.rows.clear(), cubase.undone.clear();
    }
    void agree()                    // that his goes too
    {
        w.finish();
        w.desk->goBack(kStudio, "r" + std::to_string(w.round), { false, { 1 } });
        w.run();
    }
    void tell(const std::string& steps, const std::string& is)
    {
        if (!marksOnly) printf("  %s\n  is %s\n  %s\n", steps.c_str(), is.c_str(), result().dump().c_str());
    }
    bool says(const std::string& steps, const std::string& reason, const std::string& part)
    {
        const std::string why = refused(steps);
        const bool good = why.starts_with(reason + ": ") && why.find(part) != std::string::npos;
        if (!good && !marksOnly) printf("  %s\n  %s\n", steps.c_str(), why.c_str());
        return good;
    }
    const Change& shown(size_t i = 0) { return w.shown.steps.at(i); }
    std::string old(size_t i = 0) { return shown(i).rows[0].oldValue ? shown(i).rows[0].oldValue->text : ""; }
    std::string wanted(size_t i = 0) { return shown(i).rows[0].newValue ? shown(i).rows[0].newValue->text : ""; }
};

const char kEmpty[] = "/ / BBC Strings";

void swells()
{
    Song s;
    const std::string e = "[{'kind':'expression.write'," + s.on() + ",";
    s.goes(e + "'expression':'volume','points':[[0,-20],[0.5,0],[1,'-oo']]}]", "V0:-20>2:0>4:\"-oo\" | V0:-20>2:0>4:\"-oo\" | V0:-20>2:0>4:\"-oo\" | V0:-20>2:0>4:\"-oo\" | " + std::string(kEmpty));
    s.goes(e + "'from_bar':6,'to_bar':6,'expression':'CC 11','in':'beats','points':[[0,0.25,'step'],[1,1],[9,0]]}]", "- | CC 110:0.25 1:1>4:0.625 | - | - | " + std::string(kEmpty));
    s.goes(e + "'highest':60,'expression':'Tuning','points':[[0,-2],[0.25,'0 semitones']]}]", "T0:-2>1:0 | - | - | - | " + std::string(kEmpty));
    s.goes(e + "'highest':60,'expression':'pitch bend','points':[[0,-1],[1,0]]},{'kind':'expression.write'," + s.on() + ",'highest':60,'expression':'Once','points':[[0,1]]}]", "Pitch0:-1>4:0 O0:1 | - | - | - | " + std::string(kEmpty));

    // Over one that is there, and away with it. The other one of the note stays.
    s.note(0).curves[{ 5, 0 }] = { { 0, 0.25 }, { 1, 0.125 } };
    s.note(0).curves[{ 1, 11 }] = { { 0, 0.5 } };
    s.note(2).curves[{ 5, 0 }] = { { 0, 0.5 } };
    s.goes(e + "'expression':'Volume','points':[[0,0]]}]", "CC 110:0.5 V0:0 | V0:0 | V0:0 | V0:0 | " + std::string(kEmpty));
    s.goes(e + "'expression':'Volume'}]", "CC 110:0.5 | - | - | - | " + std::string(kEmpty));

    // With notes this task writes, in a part it makes.
    s.run("[{'kind':'part.create'," + s.track(s.strings) + ",'bar':13,'bars':1,'as':'$p'},{'kind':'notes.write','part':'$p','notes':[[60,13,1,2,90],[62,13,3,2,90]]},"
          "{'kind':'expression.write','part':'$p','expression':'Volume','points':[[0,-20],[1,0]]},{'kind':'articulation.set','part':'$p','lowest':62,'articulation':'Staccato'},"
          "{'kind':'articulation.set','part':'$p','articulation':'Legato'}]");
    const uint64_t made = host::partsOf(s.strings)[2];
    CHECK(s.all(made) == "V0:-20>2:0 | V0:-20>2:0 Sta | 13Leg " && s.cubase.rows.size() == 1);
    s.his();
    s.putBack();
    CHECK(host::partsOf(s.strings).size() == 2 && s.w.windowState() == TaskState::PutBack);
}

void articulations()
{
    Song s;
    const std::string a = "[{'kind':'articulation.set'," + s.on() + ",";
    s.goes(a + "'from_bar':5,'to_bar':6,'articulation':'staccato'}]", "Sta | Sta | - | - | " + std::string(kEmpty));
    s.goes(a + "'notes':[[61,6,1]],'articulation':'ten.'},{'kind':'articulation.set'," + s.on() + ",'articulation':'Accent'}]", "Acc | Acc Ten | Acc | Acc | " + std::string(kEmpty));
    s.goes(a + "'from_bar':6,'to_bar':7,'articulation':'Legato'}]", "- | - | - | - | 6Leg 8none " + std::string(kEmpty));
    s.goes(a + "'from':[5,3],'to':[7,1],'articulation':'pizz.'},{'kind':'articulation.set'," + s.on() + ",'from':[7,1],'articulation':'Legato'},{'kind':'articulation.set'," + s.on() + ",'articulation':'Dolce'}]",
           "- | - | - | - | 5.5Piz 7Leg 5Dol " + std::string(kEmpty));
    s.goes(a + "'notes':[[61,6,1],[62,7,1]],'articulation':'Legato'}]", "- | - | - | - | 6Leg 8none " + std::string(kEmpty));      // the range of the two

    // Over others: what was there before comes back, also what an earlier part leaves.
    s.note(0).marks = { "Staccato", "Accent" };
    s.note(1).marks = { "Tenuto" };
    s.goes(a + "'to_bar':6,'articulation':'Staccato'}]", "Acc Sta | Sta | - | - | " + std::string(kEmpty));
    s.goes(a + "'articulation':'none','group':1}]", "Acc | - | - | - | " + std::string(kEmpty));
    s.goes(a + "'articulation':'none'}]", "- | - | - | - | " + std::string(kEmpty));
    s.cubase.part(s.line)->directions = { { 20, "Legato", 2 }, { 24, "Pizzicato", 2 }, { 28, "", 2 } };
    s.goes(a + "'from_bar':6,'to_bar':8,'articulation':'none','group':'bow'}]", "Acc Sta | Ten | - | - | " + std::string(kEmpty));
    s.goes(a + "'from':[6,3],'to':[7,3],'articulation':'Pizzicato'}]", "Acc Sta | Ten | - | - | 6Leg 6.5Piz 8none " + std::string(kEmpty));
    s.cubase.part(s.line)->directions = { { 20, "Legato", 2 } };
    CHECK(s.now() == "Acc Sta | Ten | - | - | 6Leg / 9Leg / BBC Strings");
    s.goes(a + "'from_bar':7,'articulation':'Pizzicato'}]", "Acc Sta | Ten | - | - | 6Leg 7Piz / 9Leg / BBC Strings");
}

void maps()
{
    Song s;
    const std::string m = "[{'kind':'expression_map.set'," + s.track(s.strings) + ",";
    s.goes(m + "'map':'brass'}]", "- | - | - | - | / / Brass");
    s.goes(m + "'map':'none'}]", "- | - | - | - | / / ");
    // With the articulations of the new one, in one task.
    s.goes(m + "'map':'Brass'},{'kind':'articulation.set'," + s.on() + ",'articulation':'Mute'}]", "- | - | - | - | / / Brass");
    s.cubase.track(s.strings)->map = "Brass";
    s.goes(m + "'map':'BBC Strings'},{'kind':'articulation.set'," + s.on() + ",'from_bar':6,'to_bar':7,'articulation':'Legato'}]", "- | - | - | - | 6Leg 8none / / BBC Strings");
    s.cubase.track(s.strings)->map = "BBC Strings";

    const std::string file = (std::filesystem::temp_directory_path() / "cunductor-test.expressionmap").string();
    std::ofstream(file) << "a map";
    std::string path = file;
    std::replace(path.begin(), path.end(), '\\', '/');
    s.cubase.mapFiles[path] = { "Winds", { { "Flutter", "", 0 } } };
    s.run(m + "'file':'" + path + "'}]");
    CHECK(s.now().ends_with("/ Winds") && s.step(0)["map"].str() == "Winds" && s.old() == "BBC Strings" && s.wanted() == "cunductor-test.expressionmap");
    // He gives it another one: his stays until he agrees.
    s.cubase.track(s.strings)->map = "Brass";
    s.his();
    s.putBack();
    CHECK(s.now().ends_with("/ Brass") && s.stepState(0) == "changed_since" && s.step(0)["why"].str() == "The track has another expression map now.");
    s.agree();
    CHECK(s.now().ends_with("/ BBC Strings") && s.stepState(0) == "put_back");
    s.cubase.track(s.strings)->map = "Brass";

    CHECK(s.says(m + "'file':'" + path + "'},{'kind':'articulation.set'," + s.on() + ",'articulation':'Flutter'}]", "map_not_read", "second task of this round"));
    s.cubase.mapFiles.clear();
    s.propose(m + "'file':'" + path + "'}]");
    s.w.click();
    CHECK(s.stepState(0) == "not_done" || s.w.windowState() == TaskState::Refused);
    CHECK(s.now().ends_with("/ Brass"));
    std::remove(file.c_str());
    CHECK(s.says(m + "'file':'" + path + "'}]", "bad_file", "no file at that path"));
    CHECK(s.says(m + "'map':'Choir'}]", "no_such_map", "\"Choir\"") && s.refusal["choices"].items().size() == 3);
    CHECK(s.says(m + "'map':'Brass'}]", "no_change", "already"));
    CHECK(s.says("[{'kind':'expression_map.set'," + s.track(s.cubase.addTrack(Fake::kAudio, "Vox")) + ",'map':'Brass'}]", "wrong_kind", "instrument or MIDI track"));
}

// The part is what has a frame, and with another map the track.
void framed()
{
    Song s;
    const auto is = [&](const std::string& steps, const std::vector<uint64_t>& tracks, const std::vector<uint64_t>& parts) {
        s.run("[" + steps + "]");
        CHECK(s.cubase.framedTracks == tracks && s.cubase.framedEvents == parts);
        s.putBack();
        CHECK(s.cubase.framedTracks.empty() && s.cubase.framedEvents.empty());
        s.w.finish();
    };
    is("{'kind':'expression.write'," + s.on() + ",'expression':'Volume','points':[[0,-20],[1,0]]}", {}, { s.line });
    is("{'kind':'articulation.set'," + s.on() + ",'articulation':'Staccato'}", {}, { s.line });
    is("{'kind':'articulation.set'," + s.on() + ",'from_bar':7,'articulation':'Pizzicato'}", {}, { s.line });
    is("{'kind':'expression_map.set'," + s.track(s.strings) + ",'map':'none'}", { s.strings }, {});
}

// Without a row of his Cubase's Undo goes through ours: his stays all the same, and that is told.
void hisMapWithoutARow()
{
    Song s;
    s.run("[{'kind':'expression_map.set'," + s.track(s.strings) + ",'map':'none'}]");
    s.cubase.track(s.strings)->map = "Brass";
    s.putBack();
    CHECK(s.now().ends_with("/ Brass") && s.stepState(0) == "put_back" && s.step(0)["why"].str() == "the track has another expression map now");
}

void whatIsShown()
{
    Song s;
    s.note(0).curves[{ 5, 0 }] = { { 0, 0.25 } };
    s.note(1).marks = { "Tenuto" };
    s.run("[{'kind':'expression.write'," + s.on() + ",'expression':'Volume','points':[[0,-20],[1,0]]},{'kind':'expression.write'," + s.on() + ",'highest':60,'expression':'Tuning','points':[[0,-1],[1,0]]},"
          "{'kind':'articulation.set'," + s.on() + ",'from_bar':6,'to_bar':6,'articulation':'Staccato'},{'kind':'articulation.set'," + s.on() + ",'to_bar':6,'articulation':'Legato'}]");
    CHECK(s.shown(0).title == "Volume, 4 notes in Line on Strings" && s.old(0) == "not all alike" && s.wanted(0) == "-20 dB rising to 0 dB");
    CHECK(s.shown(1).title == "Tuning, C3 in Line on Strings" && s.wanted(1) == "-1 semitone rising to 0 semitones" && s.shown(1).effect == Effect::Create);
    CHECK(s.shown(2).title == "Staccato, C#3 in Line on Strings" && s.old(2) == "Tenuto" && s.wanted(2) == "Staccato");
    CHECK(s.shown(3).title == "Legato, bars 5 to 6 in Line on Strings" && s.wanted(3) == "Legato");
    if (s.shown(0).title != "Volume, 4 notes in Line on Strings" && !marksOnly) for (const Change& c : s.w.shown.steps) printf("  %s\n", c.title.c_str());
    CHECK(s.step(2)["holds_for"].str() == "notes" && s.step(3)["holds_for"].str() == "range" && s.step(3)["to"].dump() == "[7,1]");
}

void refusals()
{
    Song s;
    const std::string e = "[{'kind':'expression.write'," + s.on() + ",", a = "[{'kind':'articulation.set'," + s.on() + ",";
    CHECK(s.says(e + "'expression':'Growl','points':[[0,1]]}]", "no_such_expression", "\"choices\" has its own") && s.refusal["choices"].items().size() == 5);
    CHECK(s.says(e + "'expression':'Volume','points':[[0,13]]}]", "bad_point", "in dB up to 12"));
    CHECK(s.says(e + "'expression':'Volume','points':[[0,0],[4,0]]}]", "bad_point", "\"in\":\"beats\""));
    CHECK(s.says(e + "'expression':'Pan','points':[[0.5,0],[0.2,0]]}]", "bad_point", "does not come after"));
    CHECK(s.says(e + "'expression':'Once','points':[[0,0],[1,1]]}]", "bad_point", "one value"));
    CHECK(s.says(e + "'expression':'Pan'}]", "no_change", "None of these notes has Pan"));
    CHECK(s.says(e + "'expression':'Pan','in':'beats','points':[[5,1]]}]", "bad_point", "behind the end of the note C3, which is 4"));
    CHECK(s.says(e + "'expression':'Pan','points':[[0,1]]},{'kind':'expression.write'," + s.on() + ",'lowest':63,'expression':'Pan','points':[[0,0]]}]", "twice", "second task"));
    CHECK(s.says(a + "'articulation':'Trill'}]", "no_such_articulation", "\"Trill\"") && s.refusal["choices"].items().size() == 6);
    CHECK(s.says(a + "'notes':[[60,5,1],[62,7,1]],'articulation':'Legato'}]", "holds_for_a_range", "1 other note(s)"));
    CHECK(s.says(a + "'articulation':'none'}]", "no_change", "None of these notes"));
    CHECK(s.says(a + "'to_bar':6,'articulation':'Legato'},{'kind':'articulation.set'," + s.on() + ",'from_bar':6,'articulation':'Pizzicato'}]", "twice", "in that range"));
    s.note(0).marks = { "Staccato" };       // all groups at once, and one of them
    CHECK(s.says(a + "'articulation':'none'},{'kind':'articulation.set'," + s.on() + ",'articulation':'Accent'}]", "twice", "of this group"));
    CHECK(s.says(a + "'articulation':'Accent'},{'kind':'articulation.set'," + s.on() + ",'articulation':'none'}]", "twice", "of this group"));
    s.note(0).marks.clear();
    CHECK(s.says(a + "'from_bar':20,'articulation':'Legato'}]", "out_of_range", "Nothing of the part"));

    s.cubase.part(s.after)->directions = { { 24, "Pizzicato", 2 } };
    CHECK(s.says(a + "'articulation':'Legato'}]", "other_part_holds", "\"After\" further behind on this track has \"Pizzicato\" of this group at [7,1], hidden before its start"));
    CHECK(s.refused(a + "'to_bar':6,'articulation':'Legato'}]") == "taken");
    s.cubase.part(s.after)->directions.clear();

    const uint64_t part = s.cubase.addPart(s.bare, 0, 16, "Bare");
    s.cubase.addNote(part, { 0, 1, 60, 90, 0 });
    const std::string on = "'part':'" + host::partId(part) + "'";
    CHECK(s.says("[{'kind':'articulation.set'," + on + ",'articulation':'Legato'}]", "no_map", "the project has: BBC Strings, Brass"));
    s.cubase.addNote(part, { 4, 500, 62, 90, 0 });
    CHECK(s.says("[{'kind':'expression.write'," + on + ",'expression':'CC 11','points':[[0,0],[1,1]]}]", "too_much", "about 25 000 points"));
    CHECK(s.refused("[{'kind':'expression.write'," + on + ",'expression':'CC 11','points':[[0,0,'step'],[1,1]]}]") == "taken");
    CHECK(s.says("[{'kind':'expression.write'," + on + ",'expression':'Volume','points':[[0,0]]}]", "no_expressions", "\"CC 11\""));
}

// He has worked on the notes since: his stays, and goes only when he agrees.
void hisSince()
{
    {
        Song s;
        s.run("[{'kind':'expression.write'," + s.on() + ",'expression':'Volume','points':[[0,-20],[1,0]]},{'kind':'articulation.set'," + s.on() + ",'articulation':'Staccato'}]");
        s.note(1).curves[{ 5, 0 }] = { { 0, 0.125 } };
        s.note(2).marks = { "Tenuto" };
        s.note(3).curves[{ 1, 1 }] = { { 0, 0.5 } };       // another one: nothing to do with ours
        s.his();
        s.putBack();
        CHECK(s.w.windowState() == TaskState::PutBackPart && s.now() == "- | V0:-6.02 | Ten | CC 1 0:0.5 | / / BBC Strings");
        CHECK(s.step(0)["why"].str().find("1 note was changed or deleted since and stays") != std::string::npos);
    }
    // All of them.
    Song s;
    s.run("[{'kind':'expression.write'," + s.on() + ",'highest':60,'expression':'Volume','points':[[0,-20],[1,0]]}]");
    s.note(0).curves[{ 5, 0 }] = { { 0, 0.125 } };
    s.his();
    s.putBack();
    CHECK(s.stepState(0) == "changed_since" && s.step(0)["why"].str() == "The note expression was changed." && s.now().starts_with("V0:-6.02"));
    s.agree();
    CHECK(s.stepState(0) == "put_back" && s.now().starts_with("- |"));

    Song r;
    r.run("[{'kind':'articulation.set'," + r.on() + ",'from_bar':6,'to_bar':7,'articulation':'Legato'}]");
    r.cubase.part(r.line)->directions = { { 20, "Pizzicato", 2 }, { 28, "", 2 } };
    r.his();
    r.putBack();
    CHECK(r.stepState(0) == "changed_since" && r.step(0)["why"].str() == "The articulations were changed." && r.now() == "- | - | - | - | 6Piz 8none / / BBC Strings");
    r.agree();
    CHECK(r.stepState(0) == "put_back" && r.now() == "- | - | - | - | / / BBC Strings");

    // Another map: what is there cannot be read by it.
    Song m;
    m.run("[{'kind':'articulation.set'," + m.on() + ",'articulation':'Staccato'}]");
    m.cubase.track(m.strings)->map = "Brass";
    m.his();
    m.putBack();
    CHECK(m.step(0)["why"].str() == "The track has another expression map now." && m.note(0).marks.size() == 1);
    m.agree();
    CHECK(m.stepState(0) != "put_back" && m.note(0).marks.size() == 1);
}

void otherMapOfARange()
{
    Song s;
    s.run("[{'kind':'articulation.set'," + s.on() + ",'from_bar':6,'to_bar':7,'articulation':'Legato'}]");
    const auto left = s.cubase.part(s.line)->directions.size();
    s.cubase.track(s.strings)->map = "Brass";
    s.his();
    s.putBack();
    CHECK(s.stepState(0) != "put_back" && s.step(0)["why"].str() == "The track has another expression map now." && s.cubase.part(s.line)->directions.size() == left);
}

// A part that this task splits is written to in its halves; the other way round it is refused.
void withASplit()
{
    Song s;
    const std::string split = "{'kind':'part.split'," + s.on() + ",'bar':7,'as':'$b'}", e = "{'kind':'expression.write'," + s.on() + ",'expression':'Volume','points':[[0,0]]}",
                      was = s.now();
    s.run("[" + split + "," + e + ",{'kind':'articulation.set','part':'$b','articulation':'Staccato'},{'kind':'articulation.set','part':'$b','from_bar':8,'articulation':'Legato'}]");
    const std::vector<uint64_t> parts = host::partsOf(s.strings);
    CHECK(parts.size() == 3 && s.all(parts[0]) == "V0:0 | V0:0 | " && s.all(parts[1]) == "Sta | Sta | 8Leg ");
    s.putBack();
    CHECK(host::partsOf(s.strings).size() == 2 && s.now() == was && s.w.windowState() == TaskState::PutBack);
    s.w.finish();
    CHECK(s.says("[" + e + "," + split + "]", "wrong_order", "put this step before that one"));
    CHECK(s.says("[{'kind':'articulation.set'," + s.on() + ",'articulation':'Staccato'}," + split + "]", "wrong_order", "put this step before that one"));
    CHECK(s.says("[{'kind':'articulation.set'," + s.on() + ",'articulation':'Legato'}," + split + "]", "wrong_order", "put this step before that one"));
}

// He moves the part: what holds goes with it, and goes back there.
void movedSince()
{
    Song s;
    s.run("[{'kind':'articulation.set'," + s.on() + ",'from_bar':6,'to_bar':7,'articulation':'Legato'}]");
    s.cubase.edit("Move", [](Fake& c) {
        for (auto& [id, p] : c.track("Strings")->parts) {
            if (p.name != "Line") continue;
            p.start += 64, p.end += 64;
            for (auto& [i, n] : p.notes) n.start += 64;
            for (auto& d : p.directions) d.at += 64;
        }
    });
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.all(s.line) == "- | - | - | - | ");
}

// Notes that were deleted come back with how they were played; a later step of the same task that deletes them changes nothing of that.
void deletedNotes()
{
    Song s;
    s.note(1).curves[{ 5, 0 }] = { { 0, 0.125 }, { 4.5, 0.25 } };
    s.note(1).release = 1;
    s.note(1).marks = { "Accent" };
    const std::string was = s.now();
    const std::string gone = "{'kind':'notes.delete'," + s.on() + ",'from_bar':6,'to_bar':6}";
    for (const std::string& before : { std::string(), "{'kind':'expression.write'," + s.on() + ",'expression':'Volume','points':[[0,-20],[1,0]]},{'kind':'articulation.set'," + s.on() + ",'articulation':'Staccato'}," }) {
        s.run("[" + before + gone + "]");
        CHECK(s.cubase.part(s.line)->notes.size() == 3);
        s.his();
        s.putBack();
        CHECK(s.now() == was && s.w.windowState() == TaskState::PutBack);
        if (s.now() != was && !marksOnly) printf("  %s\n", s.now().c_str());
        s.w.finish();
    }
    // A round on the note from before the deletion still goes back after it.
    s.run("[{'kind':'expression.write'," + s.on() + ",'expression':'Pan','points':[[0,1]]}]");
    const uint64_t first = s.w.round;
    s.w.finish();
    s.run("[" + gone + "]");
    s.his();
    s.putBack();
    s.w.finish();
    s.w.round = first;
    s.putBack();
    CHECK(s.now() == was && s.w.windowState() == TaskState::PutBack);
}

// What he gives the notes and parts of ours is his: note expression and articulations each for itself.
void hisOnOurs()
{
    for (const bool mark : { false, true }) {
        Song s;
        s.run("[{'kind':'notes.write'," + s.on() + ",'notes':[[72,5,1,1,90]]}]");
        Fake::Note& ours = s.cubase.part(s.line)->notes.rbegin()->second;
        mark ? void(ours.marks = { "Staccato" }) : void(ours.curves[{ 5, 0 }] = { { 0, 0.1 } });
        s.his();
        s.putBack();
        CHECK(s.cubase.part(s.line)->notes.size() == 5 && s.stepState(0) == "changed_since");
        CHECK(s.step(0)["why"].str() == (mark ? "There are more articulations in the part than before, and the notes would take theirs along." : "There is more note expression in the part than before, and the notes would take theirs along."));
    }
    Song s;
    s.run("[{'kind':'part.create'," + s.track(s.strings) + ",'bar':13,'bars':1,'as':'$p'},{'kind':'notes.write','part':'$p','notes':[[60,13,1,2,90]]},{'kind':'expression.write','part':'$p','expression':'Volume','points':[[0,-20],[1,0]]}]");
    s.cubase.part(host::partsOf(s.strings)[2])->notes.begin()->second.curves[{ 5, 1 }] = { { 0, 0.1 } };
    s.his();
    s.putBack();
    CHECK(host::partsOf(s.strings).size() == 3 && s.step(0)["why"].str().starts_with("The note expression or the articulations of the part were changed"));
}

// Without the core's service nothing is said to work, and the old steps go on as they did.
void withoutTheService()
{
    Song s;
    s.cubase.noExpression = true;
    host::stop();
    host::start(host::table());
    CHECK(s.says("[{'kind':'expression.write'," + s.on() + ",'expression':'Volume','points':[[0,0]]}]", "unavailable", "cannot read or write expression"));
    CHECK(s.says("[{'kind':'articulation.set'," + s.on() + ",'articulation':'Legato'}]", "unavailable", "Articulations"));
    CHECK(s.says("[{'kind':'expression_map.set'," + s.track(s.strings) + ",'map':'Brass'}]", "unavailable", "Expression maps"));
}

void values()
{
    const ExpressionValue volume = expressionValue(host::kVolumeExpression, {}), tuning = expressionValue(host::kTuningExpression, {});
    double v = 0;
    CHECK(volume.read(Json(0), v).empty() && std::fabs(v - 0.25) < 1e-9 && volume.text(v).en() == "0 dB");
    CHECK(volume.read(Json("-6 dB"), v).empty() && volume.json(v).dump() == "-6" && !volume.read(Json("loud"), v).empty() && !volume.read(Json("3 semitones"), v).empty());
    CHECK(tuning.read(Json(12), v).empty() && std::fabs(v - 0.55) < 1e-9 && tuning.text(v).en() == "+12 semitones");
    // Drawn steps stay steps, a line in two directions is two lines.
    std::vector<host::ExpressionPoint> p;
    for (int i = 0; i <= 20; ++i) p.push_back({ i * 0.02, i / 20.0 });
    for (int i = 1; i <= 20; ++i) p.push_back({ 0.4 + i * 0.02, 1 - i / 40.0 });
    p.push_back({ 2, 0.1 });
    const auto s = simplified(p);
    CHECK(s.size() == 4 && s[0].line && s[1].line && !s[2].line && std::fabs(s[1].at - 0.4) < 1e-6 && std::fabs(s[2].value - 0.5) < 1e-6);
    CHECK(simplified({ { 0, 0.1 }, { 1, 0.2 }, { 2, 0.3 } }).size() == 3 && !simplified({ { 0, 0.1 }, { 1, 0.2 }, { 2, 0.3 } })[0].line);
}

} // namespace

void expressionStepTests()
{
    values();
    swells();
    articulations();
    maps();
    framed();
    hisMapWithoutARow();
    whatIsShown();
    refusals();
    hisSince();
    otherMapOfARange();
    withASplit();
    movedSince();
    deletedNotes();
    hisOnOurs();
    withoutTheService();
}
