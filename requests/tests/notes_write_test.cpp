#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

void notesWriteTests()
{
    const auto notesOf = [](SongWorld& s, uint64_t part) -> std::map<uint64_t, host::FakeCubase::Note>& { return s.cubase.part(part)->notes; };
    for (const bool holds : { false, true }) {
        SongWorld s;                    // before and behind the part: written where it was asked, and counted; else it is said
        s.cubase.holdsInPart = holds;
        const uint64_t part = s.cubase.addPart(s.cubase.addTrack(host::FakeCubase::kMidi, "Keys"), 4, 8, "Line");
        s.run("[{'kind':'notes.write','part':'" + host::partId(part) + "','notes':[[36,1,4,1,100],[38,2,1,1,100],[40,3,2,1,100]]}]");
        std::vector<double> at;
        for (const auto& [id, note] : notesOf(s, part)) at.push_back(note.start);
        const Json step = s.step(0);
        if (holds) {
            CHECK(step["state"].str() != "done" && step["why"].str() == "only 1 of 3 notes can be read back as written");
            continue;
        }
        CHECK(s.stepState(0) == "done" && at == (std::vector<double>{ 3, 4, 9 }) && step["notes_outside_the_part_not_heard"].intOr(0) == 2);
        s.putBack();
        CHECK(notesOf(s, part).empty() && s.w.windowState() == TaskState::PutBack);
    }
    {
        SongWorld s;
        s.cubase.signatures[2] = { 6, 8 };
        const uint64_t keys = s.cubase.addTrack(host::FakeCubase::kMidi, "Keys"), part = s.cubase.addPart(keys, 0, 7, "Line");
        s.cubase.addNote(part, { 0, 1, 72, 90, 0 });        // his
        s.run("[{'kind':'notes.write','part':'" + host::partId(part) + "','channel':10,'notes':[[36,1,1,0.5,100],[43,1,4.5,0.5,1],[60,2,6,1,127]]}]");
        auto& all = notesOf(s, part);
        CHECK(all.size() == 4);
        std::vector<host::FakeCubase::Note> n;
        for (const auto& [id, note] : all) n.push_back(note);
        CHECK(n[1].start == 0 && n[1].length == 0.5 && n[1].pitch == 36 && n[1].velocity == 100 && n[1].channel == 9 && n[2].start == 3.5);
        CHECK(n[3].start == 6.5 && n[3].length == 0.5);        // in 6/8 a beat is an eighth
        const Change& t = s.w.shown.steps[0];
        CHECK(t.title == "Notes in Line on Keys" && t.summary == "3 notes, bars 1 to 2" && t.rows[0].newValue->text == "bars 1 to 2, C1 to C3" && s.w.totals() == "3 new notes");
        CHECK(s.step(0)["count"].intOr(0) == 3 && s.stepState(0) == "done" && s.cubase.rows.size() == 1);

        // One of them is changed: that one stays, and it is said.
        s.cubase.edit("his", [](host::FakeCubase& c) { std::prev(c.track("Keys")->parts.begin()->second.notes.end())->second.pitch = 61; });
        s.putBack();
        CHECK(notesOf(s, part).size() == 2 && s.w.windowState() == TaskState::PutBackPart && s.step(0)["why"].str() == "1 note was changed since and stays.");
        CHECK(s.stepState(0) == "kept" && s.w.stepMessage(0) == "1 note was changed since and stays.");
    }
    {
        SongWorld s;                    // all of them changed; then he deletes them
        const uint64_t part = s.cubase.addPart(s.cubase.addTrack(host::FakeCubase::kMidi, "Keys"), 0, 8, "Line");
        s.run("[{'kind':'notes.write','part':'" + host::partId(part) + "','notes':[[36,1,1,1,100]]}]");
        CHECK(s.w.shown.steps[0].rows[0].newValue->text == "bar 1, C1");
        s.cubase.edit("his", [](host::FakeCubase& c) { c.track("Keys")->parts.begin()->second.notes.begin()->second.velocity = 5; });
        s.putBack();
        CHECK(notesOf(s, part).size() == 1 && s.stepState(0) == "changed_since" && s.step(0)["why"].str() == "The notes were changed.");
        s.cubase.edit("his", [](host::FakeCubase& c) { c.track("Keys")->parts.begin()->second.notes.clear(); });
        s.later();
        CHECK(s.w.windowState() == TaskState::PutBack && s.result()["state"].str() == "put_back" && s.result()["reason"].str() == "undone_in_cubase");
    }
    {
        SongWorld s;                    // the part has moved between the window and the click
        const uint64_t part = s.cubase.addPart(s.cubase.addTrack(host::FakeCubase::kMidi, "Keys"), 0, 8, "Line");
        s.propose("[{'kind':'notes.write','part':'" + host::partId(part) + "','notes':[[36,1,1,1,100]]}]");
        s.cubase.part(part)->start = 4;
        s.w.click();
        CHECK(notesOf(s, part).empty() && s.w.windowState() == TaskState::Refused && s.w.stepMessage(0) == "The project has changed since the step was checked: the part was moved or resized.");
    }
    {
        SongWorld s;
        const uint64_t part = s.cubase.addPart(s.cubase.addTrack(host::FakeCubase::kMidi, "Keys"), 4, 8, "Line");
        const auto one = [&](const std::string& note) { return s.refused("[{'kind':'notes.write','part':'" + host::partId(part) + "','notes':[[36,2,1,1,100]," + note + "]}]"); };
        CHECK(one("[36,2,1,1]").starts_with("bad_note: Note 2 is not [pitch, bar, beat") && one("{}").starts_with("bad_note") && one("[36.5,2,1,1,100]").starts_with("bad_note"));
        CHECK(one("[128,2,1,1,100]") == "bad_note: Note 2 has pitch 128; pitches go from 0 to 127, 60 is C3." && one("[-1,2,1,1,100]").starts_with("bad_note"));
        CHECK(one("[36,2,1,1,0]") == "bad_note: Note 2 has velocity 0; it goes from 1 to 127." && one("[36,2,1,1,128]").starts_with("bad_note"));
        CHECK(one("[36,2,5,1,100]") == "bad_note: Note 2 is on beat 5; bar 2 is in 4/4, its first beat is 1." && one("[36,2,0,1,100]").starts_with("bad_note"));
        // The part's borders are no limits: before it, behind it, across its end. The project's are.
        CHECK(one("[36,1,4,1,100]") == "taken" && one("[36,3,1,1,100]") == "taken" && one("[36,2,4,1.5,100]") == "taken");
        CHECK(one("[36,100,4,2,100]") == "bad_note: Note 2 ends after the project does." && one("[36,100,4,1,100]") == "taken");
        CHECK(one("[36,2,1,0,100]").find("the shortest is") != std::string::npos && one("[36,2,1,-1,100]").starts_with("bad_note") && one("[36,2,1,1e300,100]").starts_with("bad_note"));
        CHECK(one("[36,99999999999,1,1,100]").find("which this project does not have") != std::string::npos && one("[36,-3,1,1,100]").starts_with("bad_note"));
        const std::string in = "[{'kind':'notes.write','part':'" + host::partId(part) + "',";
        CHECK(s.refused(in + "'notes':[]}]").starts_with("bad_step") && s.refused(in + "'channel':17,'notes':[[36,2,1,1,100]]}]").starts_with("bad_step"));
        CHECK(s.refused("[{'kind':'notes.write','part':'" + s.track("Keys") + "','notes':[[36,2,1,1,100]]}]").starts_with("unknown_id"));
        std::string many = in + "'notes':[";
        for (int i = 0; i < 2000; ++i) many += std::string(i ? "," : "") + "[36,2,1,1,100]";
        CHECK(s.refused(many + "]}]") == "taken" && s.refused(many + ",[36,2,1,1,100]]}]").starts_with("too_many_notes"));
        CHECK(s.refused(many + "]}," + in.substr(1) + "'notes':[[36,2,1,1,100]]}]").starts_with("too_many_notes"));
        s.cubase.part(part)->locked = true;
        s.propose(in + "'notes':[[36,2,1,1,100]]}]");
        CHECK(s.w.status(s.key)["state"].isNull());
    }
}
