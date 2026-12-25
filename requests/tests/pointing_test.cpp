// What he points at, as "context" and "project" tell it.
#include "cunductor/host.h"
#include "cunductor/requests.h"
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

Json ask(const char* op)
{
    Request r;
    r.op = op;
    const Work work = answer(r);
    for (int i = 0; i < 1000; ++i)
        if (const auto reply = work()) return reply->ok ? reply->result : Json::object().set("code", reply->code);
    return {};
}
Json pointing() { return ask("context")["pointing"]; }

struct Song : SongWorld {
    uint64_t bass = cubase.addTrack(host::FakeCubase::kMidi, "Bass"), vox = cubase.addTrack(host::FakeCubase::kAudio, "Vox");
    uint64_t verse = cubase.addPart(bass, 16, 32, "Verse");
};

void onlyWhatIsThere()
{
    Song s;
    s.cubase.right = 16;
    s.cubase.cursor = 33.5;
    CHECK(pointing().dump() == "{\"locators\":{\"from\":[1,1],\"to\":[5,1],\"cycle\":false},\"cursor\":[9,2.5]}");
    s.cubase.leaveProject();
    CHECK(pointing().isNull());
}

void whatIsMeant()
{
    Song s;
    s.cubase.signatures[3] = { 3, 4 };                      // bar 3 starts at 8, bar 5 at 14
    auto& his = s.cubase.his;
    s.cubase.cycle = true;
    s.cubase.left = 8;
    s.cubase.right = 14;
    CHECK(pointing()["here"].dump() == "{\"from\":[3,1],\"to\":[5,1],\"by\":\"cycle\"}");
    s.cubase.part(s.verse)->selected = true;                // bar 5 beat 3 to bar 11
    CHECK(pointing()["here"].dump() == "{\"from\":[5,3],\"to\":[11,1],\"by\":\"selection\",\"disagrees\":[\"cycle\"]}");
    CHECK(pointing()["parts"].dump() == "{\"count\":1,\"from\":[5,3],\"to\":[11,1]}");
    s.cubase.audio(s.cubase.addAudio(s.vox, 8, 11, "take 1"))->selected = true;
    Json p = pointing();
    CHECK(p["here"].dump() == "{\"from\":[3,1],\"to\":[11,1],\"by\":\"selection\"}");      // the cycle is inside of it
    CHECK(p["audio"].dump() == "{\"count\":1,\"from\":[3,1],\"to\":[4,1],\"list\":[{\"from\":[3,1],\"to\":[4,1],\"track\":\"" + host::trackId(s.vox) + "\",\"name\":\"take 1\"}]}");

    s.cubase.addNote(s.verse, { 17, 1, 40, 90, 0, true });
    CHECK(!pointing().has("notes"));                        // its editor is closed: left over
    his.editedParts = { s.verse };
    p = pointing();
    CHECK(p["here"].dump() == "{\"from\":[6,1],\"to\":[6,2],\"by\":\"notes\",\"disagrees\":[\"cycle\"]}" && p["notes"]["count"].intOr(0) == 1 && p["notes"]["parts"].dump() == "[{\"part\":\"" + host::partId(s.verse) + "\",\"count\":1}]");
    const uint64_t lead = s.cubase.addPart(s.bass, 40, 48, "Lead");
    s.cubase.addNote(lead, { 41, 1, 60, 90, 0, true });
    CHECK(pointing()["notes"]["count"].intOr(0) == 1);      // that part is not in the editor
    his.editedParts = { lead, s.verse };
    CHECK(pointing()["notes"]["parts"].dump() == "[{\"part\":\"" + host::partId(lead) + "\",\"count\":1},{\"part\":\"" + host::partId(s.verse) + "\",\"count\":1}]");
    his.editedParts = { s.verse };

    his.editorRange = { 20, 23 };
    p = pointing();
    CHECK(p["here"]["by"].str() == "editor_range" && p["here"]["disagrees"].dump() == "[\"notes\",\"cycle\"]");
    CHECK(p["editor_range"].dump() == "{\"from\":[7,1],\"to\":[8,1],\"parts\":[\"" + host::partId(s.verse) + "\"]}");

    his.range = { 8, 11 };
    his.rangeTracks = { s.bass, s.vox };
    p = pointing();
    CHECK(p["here"].dump() == "{\"from\":[3,1],\"to\":[4,1],\"by\":\"range\",\"disagrees\":[\"editor_range\",\"notes\"]}");
    CHECK(p["range"].dump() == "{\"from\":[3,1],\"to\":[4,1],\"tracks\":[\"" + host::trackId(s.bass) + "\",\"" + host::trackId(s.vox) + "\"]}");
    s.cubase.cycle = false;
    CHECK(pointing()["here"]["disagrees"].dump() == "[\"editor_range\",\"notes\"]" && pointing()["locators"]["cycle"].isBool());
}

void anOldCore()
{
    Song s;
    CHECK(!pointing().has("incomplete"));
    host::stop();
    s.cubase.oldView = true;
    CHECK(host::start(host::table()).empty());
    CHECK(pointing()["incomplete"].boolOr(false) && pointing().has("cursor"));
}

void sections()
{
    Song s;
    CHECK(!ask("project").has("sections"));
    s.cubase.markers = { { 0, 0, 1, "Intro" }, { 16, 32, 1, "Chorus", true }, { 32, 32, 2, "" }, { 64, 64, 3, "Outro" } };
    CHECK(ask("project")["sections"].dump() ==
          "[{\"name\":\"Intro\",\"number\":1,\"from\":[1,1],\"to\":[9,1]},{\"name\":\"Chorus\",\"number\":1,\"from\":[5,1],\"to\":[9,1],\"cycle\":true},"
          "{\"number\":2,\"from\":[9,1],\"to\":[17,1]},{\"name\":\"Outro\",\"number\":3,\"from\":[17,1]}]");
    CHECK(pointing()["markers"].dump() == "[{\"name\":\"Chorus\",\"number\":1,\"from\":[5,1],\"to\":[9,1],\"cycle\":true}]");
}

// All of it is read while the core keeps its track lists.
void inOneGo()
{
    Song s;
    auto& his = s.cubase.his;
    his.range = { 8, 11 };
    his.rangeTracks = { s.bass, s.vox };
    his.editedParts = { s.verse };
    s.cubase.part(s.verse)->selected = true;
    s.cubase.markers = { { 0, 0, 1, "Intro" } };
    const auto select = [&](const char* file) { s.cubase.audio(s.cubase.addAudio(s.vox, 8, 11, file))->selected = true; };
    select("take 1");
    s.cubase.asked.clear();
    s.cubase.askedApart = 0;
    CHECK(pointing()["audio"]["count"].intOr(0) == 1 && s.cubase.asked["eventInfo"] > 0);
    for (int i = 1; i < 40; ++i) select("take");
    CHECK(pointing()["audio"]["count"].intOr(0) == 40 && s.cubase.asked["eventList"] > 0);
    CHECK(ask("project").has("sections"));
    for (const char* read : { "selectedRange", "editorRange", "noteList", "partInfo", "selectedList", "markerList" }) CHECK(s.cubase.asked[read] > 0);
    CHECK(s.cubase.askedApart == 0);
}

} // namespace

void pointingTests()
{
    onlyWhatIsThere();
    whatIsMeant();
    anOldCore();
    sections();
    inOneGo();
}
