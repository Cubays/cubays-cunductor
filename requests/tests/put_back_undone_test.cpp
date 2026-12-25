// His Undo and Redo of a put back that was written by itself, and our own rows on top of the one that is to go back.
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using Fake = host::FakeCubase;

struct Rounds : SongWorld {
    uint64_t verse;
    Rounds() : verse(cubase.addPart(cubase.addTrack(Fake::kMidi, "Keys"), 0, 16, "Verse"))
    {
        for (int i = 0; i < 4; ++i) cubase.addNote(verse, { i * 2.0, 1, 48 + i, 100, 0 });
    }
    std::string of(const std::string& rest) const { return "'part':'" + host::partId(verse) + "'," + rest + "}"; }
    void round(const std::string& steps)
    {
        run("[" + steps + "]");
        w.finish();
    }
    std::string state(const std::string& r) { return (*w.desk->history(r, false))["state"].str(); }
    // each: he has agreed to every change, so it is written by itself and his row stays.
    Json back(const std::string& r, bool each = false)
    {
        Agreed agreed;
        for (int64_t n = 1; each && n <= (*w.desk->history(r, false))["changes"].intOr((int64_t)(*w.desk->history(r, false))["changes"].items().size()); ++n) agreed.changes.push_back(n);
        const Json first = *w.desk->goBack(kStudio, r, agreed);
        if (first["state"].str() == "not_taken") return first;
        w.run();
        return *w.desk->backResult(r);
    }
    std::vector<int> pitches()
    {
        std::vector<int> all;
        for (const auto& [id, n] : cubase.part(verse)->notes) all.push_back(n.pitch);
        std::sort(all.begin(), all.end());
        return all;
    }
};

const std::vector<int> kBefore = { 48, 49, 50, 51 };

// Every kind of step that keeps in mind how it left a part.
void followed()
{
    const struct { const char *kind, *rest; } kinds[] = {
        { "notes.change", "'transpose':12" },
        { "notes.delete", "'highest':49" },
        { "notes.write", "'notes':[[60,2,1,1,100]]" },
        { "controllers.write", "'controller':1,'points':[[1,1,10],[2,1,90]]" },
        { "part.move", "'bar':3" },
        { "part.rename", "'name':'Intro'" },
    };
    for (const auto& k : kinds) {
        Rounds s;
        s.round("{'kind':'" + std::string(k.kind) + "'," + s.of(k.rest));
        const Fake::Part after = *s.cubase.part(s.verse);
        const std::vector<int> pitches = s.pitches();
        const auto asAfter = [&] {
            const Fake::Part& now = *s.cubase.part(s.verse);
            return now.start == after.start && now.name == after.name && now.controllers.size() == after.controllers.size() && s.pitches() == pitches;
        };
        s.his();
        CHECK(s.back("r1", true)["state"].str() == "put_back" && s.pitches() == kBefore && !asAfter());
        s.cubase.undo();                    // the put back
        s.later();
        const bool done = s.state("r1") == "done";
        CHECK(done && asAfter());
        if (!done) printf("  %s %s\n", k.kind, s.state("r1").c_str());
        s.cubase.redo();
        s.later();
        CHECK(s.state("r1") == "put_back" && s.pitches() == kBefore);
        s.cubase.undo();
        s.cubase.undo();                    // his own row, and now ours is the newest
        s.later();
        const Json j = s.back("r1");
        CHECK(j["state"].str() == "put_back" && j["held_back"].items().empty() && s.pitches() == kBefore && s.cubase.rows.empty());
        s.w.desk->open(1);
        CHECK(s.w.view.opened->line.state == "Put back" && s.w.view.opened->message.empty());
    }
}

// Two steps on the same notes, and he goes on with them.
void inTheRightOrder()
{
    Rounds s;
    s.round("{'kind':'notes.change'," + s.of("'transpose':12") + ",{'kind':'part.move'," + s.of("'bar':3") + ",{'kind':'notes.change'," + s.of("'transpose':1"));
    s.his();
    CHECK(s.back("r1", true)["state"].str() == "put_back" && s.pitches() == kBefore && s.cubase.part(s.verse)->start == 0);
    s.cubase.undo();
    s.later();
    CHECK(s.state("r1") == "done" && s.pitches() == (std::vector{ 61, 62, 63, 64 }));
    s.his();
    const Json j = s.back("r1", true);
    CHECK(j["state"].str() == "put_back" && j["overwrote"].items().empty() && s.pitches() == kBefore && s.cubase.part(s.verse)->start == 0);

    Rounds moved;                           // the new notes are where the part has gone
    moved.round("{'kind':'notes.write'," + moved.of("'notes':[[60,2,1,1,100]]") + ",{'kind':'part.move'," + moved.of("'bar':3"));
    moved.his();
    moved.back("r1", true);
    moved.cubase.undo();
    moved.later();
    CHECK(moved.state("r1") == "done");
    moved.his();
    const Json k = moved.back("r1", true);
    CHECK(k["state"].str() == "put_back" && k["overwrote"].items().empty() && moved.pitches() == kBefore && moved.cubase.part(moved.verse)->start == 0);
}

// A row of ours on top is never called his.
void ourRowsOnTop()
{
    Rounds s;
    s.round("{'kind':'notes.change'," + s.of("'transpose':12"));
    s.round("{'kind':'part.rename'," + s.of("'name':'Intro'"));
    s.his();
    s.back("r2", true);
    s.cubase.rows.erase(s.cubase.rows.end() - 2);          // his is not there any more, only the put back
    CHECK(s.cubase.rows.size() == 3);
    const Json j = s.back("r1");
    CHECK(j["state"].str() == "put_back" && j["with"].items().empty() && s.cubase.rows.empty() && s.pitches() == kBefore && s.cubase.part(s.verse)->name == "Verse");
    CHECK(s.state("r2") == "put_back");

    Rounds undone;                          // he has undone the put back: that round is in the way again, as one of ours
    undone.round("{'kind':'notes.change'," + undone.of("'transpose':12"));
    undone.round("{'kind':'part.rename'," + undone.of("'name':'Intro'"));
    undone.his();
    undone.back("r2", true);
    undone.cubase.undo();
    undone.cubase.undo();
    undone.later();
    const Json k = undone.back("r1");
    CHECK(k["state"].str() == "put_back" && k["with"].dump() == "[\"r2\"]" && undone.cubase.rows.empty() && undone.pitches() == kBefore);

    Rounds older;                           // of an older round: Undo would bring that one's change back
    older.round("{'kind':'part.rename'," + older.of("'name':'Intro'"));
    older.round("{'kind':'notes.change'," + older.of("'transpose':12"));
    older.his();
    older.back("r1", true);
    older.cubase.rows.erase(older.cubase.rows.end() - 2);
    const Json m = older.back("r2");
    CHECK(m["state"].str() == "put_back" && m["with"].items().empty() && older.pitches() == kBefore && older.cubase.part(older.verse)->name == "Verse" && older.state("r1") == "put_back");
}

// The list says it too: to the client while he looks at another round, and in the panel.
void theList()
{
    Rounds s;
    s.round("{'kind':'part.rename'," + s.of("'name':'Intro'"));
    s.round("{'kind':'notes.change'," + s.of("'transpose':12"));
    s.w.desk->showPanel();
    s.w.desk->open(2);
    s.cubase.undo();
    s.cubase.undo();
    s.later();
    const Json list = s.w.desk->history();
    CHECK(list["rounds"].items()[0]["state"].str() == "put_back" && list["rounds"].items()[1]["state"].str() == "put_back");
    s.w.desk->open(0);
    s.later();
    s.cubase.redo();
    s.cubase.redo();
    s.later();
    CHECK(s.w.view.rounds.size() == 2 && s.w.view.rounds[0].state == "Done");
    s.cubase.undo();
    s.later();
    CHECK(s.w.view.rounds[0].state == "Put back" && s.w.view.rounds[1].state == "Done");
}

// The third round has set what the first one had. It goes back, and nobody looks before the second one is to go too.
void replacedAndBack()
{
    Rounds s;
    s.round("{'kind':'part.rename'," + s.of("'name':'Intro'") + ",{'kind':'chords.write','chords':[[1,1,'C']]}");
    s.round("{'kind':'part.rename'," + s.of("'name':'Hook'") + ",{'kind':'chords.write','chords':[[1,1,'F']]}");
    s.round("{'kind':'part.rename'," + s.of("'name':'Intro'") + ",{'kind':'chords.write','chords':[[1,1,'C']]}");
    for (const char* const round : { "r3", "r2", "r1" }) {
        const Json j = s.back(round);
        CHECK(j["state"].str() == "put_back" && j["went_back"].intOr(0) == 2 && j["with"].items().empty());
    }
    CHECK(s.cubase.part(s.verse)->name == "Verse" && s.cubase.chords.empty());
}

// It goes back, he does it again and gives it a third name or place, before anyone has looked: ours, and in the project.
void redoneAndChanged()
{
    for (const char* const step : { "part.rename", "part.move", "track.rename" })
        for (const bool byHand : { false, true }) {
            Rounds s;
            const std::string k = step;
            s.round("{'kind':'" + k + "'," + (k == "part.move" ? s.of("'bar':3") : k == "part.rename" ? s.of("'name':'Intro'") : "'track':'" + s.track("Keys") + "','name':'Piano'}"));
            const auto third = [&](bool set) {
                Fake::Part& part = *s.cubase.part(s.verse);
                if (k == "track.rename") return set ? s.cubase.tracks.back().name = "Organ", true : s.cubase.tracks.back().name == "Organ";
                if (k == "part.rename") return set ? part.name = "Bridge", true : part.name == "Bridge";
                return set ? part.start = 24, true : part.start == 24;
            };
            if (byHand) s.cubase.undo(), s.later();
            else s.back("r1");
            CHECK(s.state("r1") == "put_back");
            s.cubase.redo();
            third(true);
            s.his();
            s.later();
            CHECK(s.state("r1") != "put_back");
            const Json j = s.back("r1");
            CHECK(j["state"].str() == "not_taken" && j["reason"].str() == "not_on_top" && third(false));
            CHECK(s.back("r1", true)["state"].str() == "put_back" && !third(false));
            s.cubase.undo();                    // his Undo of that put back: his own is there again
            s.later();
            CHECK(third(false) && s.state("r1") != "put_back");
        }
}

} // namespace

void putBackUndoneTests()
{
    followed();
    inTheRightOrder();
    ourRowsOnTop();
    theList();
    replacedAndBack();
    redoneAndChanged();
}
