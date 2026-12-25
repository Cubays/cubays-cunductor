// notes.change and notes.delete.
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using Fake = host::FakeCubase;

struct Line : SongWorld {
    uint64_t part;
    std::string id;
    Line() : part(cubase.addPart(cubase.addTrack(Fake::kMidi, "Keys"), 0, 16, "Line")), id(host::partId(part))
    {
        for (int i = 0; i < 8; ++i) cubase.addNote(part, { i * 2 + 0.03, 0.5, 48 + i, 80 + i, 0 });      // C2 .. G2, two in a bar, a little late
    }
    std::string change(const std::string& what) const { return "{'kind':'notes.change','part':'" + id + "'," + what + "}"; }
    std::string remove(const std::string& which) const { return "{'kind':'notes.delete','part':'" + id + "'" + which + "}"; }
    std::vector<Fake::Note> all()
    {
        std::vector<Fake::Note> out;
        for (const auto& [n, note] : cubase.part(part)->notes) out.push_back(note);
        return out;
    }
};

bool near(double a, double b) { return std::fabs(a - b) < 1e-4; }

void changes()
{
    Line s;
    s.run("[" + s.change("'from_bar':2,'to_bar':3,'transpose':12") + "," + s.change("'grid':'1/16'") + "," + s.change("'highest':50,'velocity':100,'length':1,'to_channel':10") + "]");
    auto n = s.all();
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.rows.size() == 1);
    CHECK(n[1].pitch == 49 && n[2].pitch == 62 && n[5].pitch == 65 && n[6].pitch == 54);
    for (int i = 0; i < 8; ++i) CHECK(near(n[(size_t)i].start, i * 2));
    CHECK(n[0].velocity == 100 && n[0].channel == 9 && near(n[0].length, 1) && n[2].velocity == 82 && n[2].channel == 0);        // the second went up before
    const std::vector<Change>& shown = s.w.shown.steps;
    CHECK(shown[0].title == "Change 4 notes in Line on Keys" && shown[0].rows[0].oldValue->text == "D2 to F2" && shown[0].rows[0].newValue->text == "D3 to F3, 12 semitones higher");
    CHECK(shown[1].rows[0].oldValue->text == "from bar 1 beat 1.03" && shown[1].rows[0].newValue->text == "from bar 1 beat 1, on the 1/16 grid");
    CHECK(shown[2].rows[0].oldValue->text == "0.5 beats long, velocity 80 to 81, channel 1" && shown[2].rows[0].newValue->text == "1 beats long, velocity 100, channel 10");
    CHECK(shown[0].effect == Effect::Change);

    s.cubase.edit("his", [](Fake& c) { c.addTrack(Fake::kMidi, "New"); });        // so Cubase's own Undo cannot do it
    s.putBack();
    n = s.all();
    CHECK(s.w.windowState() == TaskState::PutBack);
    for (int i = 0; i < 8; ++i) CHECK(n[(size_t)i].pitch == 48 + i && n[(size_t)i].velocity == 80 + i && near(n[(size_t)i].start, i * 2 + 0.03) && near(n[(size_t)i].length, 0.5) && n[(size_t)i].channel == 0);
}

// He pulls a border of the part, or moves it: the notes go back to where they were in the music, or in the part.
void pulledOrMoved()
{
    const struct { double start, end, notes; const char* what; } kHis[] = {
        { 12, 36, 0, "longer to the left" }, { 20, 36, 0, "shorter from the left" }, { 16, 40, 0, "longer to the right" }, { 12, 40, 0, "longer on both sides" },
        { 24, 44, 8, "moved" }, { 24, 40, 8, "moved and shortened" }, { 20, 44, 8, "moved and longer to the left" },
    };
    for (const auto& his : kHis)
        for (const bool deleted : { false, true }) {
            Line s;
            const uint64_t part = s.cubase.addPart(s.cubase.addTrack(Fake::kMidi, "Lead"), 16, 36, "Lead");
            for (int i = 0; i < 3; ++i) s.cubase.addNote(part, { 24.0 + i, 0.5, 60 + i, 90, 0 });
            const std::string on = "'part':'" + host::partId(part) + "'";
            s.run("[" + (deleted ? "{'kind':'notes.delete'," + on + ",'highest':60}" : "{'kind':'notes.change'," + on + ",'highest':60,'later':1}") +
                  ",{'kind':'controllers.write'," + on + ",'controller':1,'points':[[7,1,10],[8,1,90]]}]");
            Fake::Part& p = *s.cubase.part(part);
            p.start = his.start, p.end = his.end;
            for (auto& [id, n] : p.notes) n.start += his.notes;
            for (auto& e : p.controllers) e.at += his.notes;
            s.his();
            s.later();
            s.putBack();
            std::vector<double> at;
            for (const auto& [id, n] : s.cubase.part(part)->notes) at.push_back(n.start - his.notes);
            std::sort(at.begin(), at.end());
            const bool home = at.size() == 3 && near(at[0], 24) && near(at[1], 25) && near(at[2], 26) && s.cubase.part(part)->controllers.empty() && s.w.windowState() == TaskState::PutBack;
            CHECK(home);
            if (!home) printf("  %s, %s: %zu notes, first %g, %zu controllers, %s\n", his.what, deleted ? "deleted" : "changed", at.size(), at.empty() ? 0 : at[0], s.cubase.part(part)->controllers.size(), s.w.heading().c_str());
        }
}

void single()
{
    Line s;
    s.run("[" + s.change("'notes':[[49,1,3.03,0.5,81]],'pitch':60,'start':[4,2.5]") + "]");
    CHECK(s.all()[1].pitch == 60 && near(s.all()[1].start, 13.5) && s.all()[0].pitch == 48);
    CHECK(s.w.shown.steps[0].title == "Change C#2 in Line on Keys" && s.w.shown.steps[0].rows[0].oldValue->text == "C#2, bar 1 beat 3.03" && s.w.shown.steps[0].rows[0].newValue->text == "C3, bar 4 beat 2.5");
    s.putBack();
    CHECK(s.all()[1].pitch == 49 && near(s.all()[1].start, 2.03) && s.cubase.rows.empty());

    Line r;                                 // by chance, but never out of the part, and only a little
    r.run("[" + r.change("'random_velocity':5,'random_start':0.02") + "]");
    bool moved = false;
    for (int i = 0; i < 8; ++i) {
        const auto n = r.all()[(size_t)i];
        CHECK(std::abs(n.velocity - 80 - i) <= 5 && std::fabs(n.start - i * 2 - 0.03) <= 0.0201);
        moved |= n.velocity != 80 + i;
    }
    CHECK(moved && r.w.windowState() == TaskState::Done);
}

void hisChanges()
{
    Line s;                                 // he has changed one of them since
    s.run("[" + s.change("'transpose':12") + "]");
    s.cubase.edit("his", [](Fake& c) { c.track("Keys")->parts.begin()->second.notes.begin()->second.pitch = 70; });
    s.putBack();
    CHECK(s.all()[0].pitch == 70 && s.all()[1].pitch == 49 && s.w.windowState() == TaskState::PutBackPart && s.step(0)["why"].str() == "1 note was changed or deleted since and stays.");

    Line u;                                 // his own Undo
    u.run("[" + u.change("'transpose':12") + "]");
    u.cubase.undo();
    u.later();
    CHECK(u.w.windowState() == TaskState::PutBack && u.stepState(0) == "put_back");

    Line w;                                 // another note between the window and the click
    w.propose("[" + w.change("'transpose':12") + "]");
    w.cubase.addNote(w.part, { 1, 1, 40, 90, 0 });
    w.w.click();
    CHECK(w.all()[0].pitch == 48 && w.cubase.rows.empty() && w.w.windowState() != TaskState::Done);
}

void deletes()
{
    for (const bool his : { false, true }) {
        Line s;
        s.run("[" + s.remove(",'to_bar':1") + "," + s.change("'transpose':-12") + "]");
        CHECK(s.all().size() == 6 && s.all()[0].pitch == 38 && s.w.windowState() == TaskState::Done && s.cubase.rows.size() == 1);
        CHECK(s.w.shown.steps[0].title == "Delete 2 notes in Line on Keys" && s.w.shown.steps[0].rows[0].oldValue->text == "C2 to C#2, from bar 1 beat 1.03" && s.w.shown.steps[0].effect == Effect::Delete);
        CHECK(s.w.totals() == "2 notes deleted, 6 notes changed");
        if (his) s.cubase.edit("his", [](Fake& c) { c.addTrack(Fake::kMidi, "New"); });
        s.putBack();
        CHECK(s.all().size() == 8 && s.w.windowState() == TaskState::PutBack && (his || s.cubase.rows.empty()));
        int low = 127;
        for (const auto& n : s.all()) low = std::min(low, n.pitch);
        CHECK(low == 48);
        s.later();
        CHECK(s.w.windowState() == TaskState::PutBack);
    }
    Line w;                                 // written and thinned out in one task
    w.run("[{'kind':'notes.write','part':'" + w.id + "','notes':[[90,1,1,1,100],[91,1,2,1,100]]}," + w.remove(",'lowest':91") + "," + w.change("'lowest':90,'velocity':50") + "]");
    CHECK(w.all().size() == 9 && w.all()[8].velocity == 50 && w.w.windowState() == TaskState::Done && w.stepState(0) == "done");
}

void refusals()
{
    Line s;
    const auto one = [&](const std::string& what) { return s.refused("[" + s.change(what) + "]"); };
    CHECK(one("'transpose':90") == "out_of_range: a note would lie outside the MIDI range, 0 to 127." && one("'later':-1") == "out_of_range: a note would start before the project does.");
    CHECK(one("'later':500") == "out_of_range: a note would end after the project does." && one("'later':20") == "taken" && one("'length':500") == "out_of_range: a note would end after the project does.");
    CHECK(one("'lowest':100,'transpose':1") == "no_such_notes: There is no such note in this part." && one("'lowest':1") == "bad_step: it says nothing to change.");
    CHECK(one("'velocity':80,'highest':48") == "no_change: Those notes are like that already." && one("'grid':'1/7'").starts_with("bad_step: \"grid\""));
    CHECK(one("'start':[1,1]").starts_with("bad_step: \"start\" is for a single note") && one("'velocity':0").starts_with("bad_step") && one("'pitch':1,'transpose':1").starts_with("bad_step"));
    CHECK(one("'notes':[[48,3,1]],'velocity':1") == "bad_step: Note 1 [48,3,1] is not in the part." && one("'from_bar':9999,'velocity':1") == "no_such_notes: There is no such note in this part.");
    CHECK(s.refused("[" + s.remove("") + "," + s.change("'velocity':1") + "]").starts_with("no_such_notes"));
    s.cubase.part(s.part)->locked = true;
    s.propose("[" + s.change("'velocity':1") + "]");
    CHECK(s.w.status(s.key)["state"].isNull());
}

} // namespace

void notesChangeTests()
{
    changes();
    pulledOrMoved();
    single();
    hisChanges();
    deletes();
    refusals();
}
