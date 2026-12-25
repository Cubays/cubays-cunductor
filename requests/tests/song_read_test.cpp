// The reading of what holds for the whole song, and what the project list says of it.
#include "cunductor/requests.h"
#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;
using C = host::FakeCubase;

namespace {

Json ask(const char* op, std::string args = "{}")
{
    std::replace(args.begin(), args.end(), '\'', '"');
    Request r;
    r.op = op;
    r.args = *Json::parse(args);
    Work w = answer(r);
    std::optional<Reply> reply;
    for (int i = 0; !reply && i < 1000; ++i) reply = w();
    return reply->result;
}

void reading()
{
    SongWorld s;
    const uint64_t bass = s.cubase.addTrack(C::kMidi, "Bass");
    CHECK(ask("project")["time"].dump() == "{\"tempo\":120,\"time_signature\":\"4/4\",\"first_bar\":1,\"last_bar\":100}");
    CHECK(ask("song").dump().starts_with("{\"first_bar\":1,\"last_bar\":100,\"tempo\":120,\"time_signature\":\"4/4\""));

    s.cubase.fixedTempo = false;            // on, with one tempo: still short
    s.cubase.tempo = { { 0, 100 } };
    CHECK(ask("project")["time"]["tempo"].numberOr(0) == 100 && !ask("project")["time"].has("tempo_changes"));

    s.cubase.tempo = { { 0, 100 }, { 32, 100 }, { 40, 80, true } };
    s.cubase.signatures[17] = { 7, 8 };
    s.cubase.signatures[18] = { 4, 4 };
    s.cubase.chords = { { 0, 9, 9, 0x44 }, { 36, 7, 11, 0x48 } };
    s.cubase.markers = { { 0, 0, 1, "Intro" }, { 16, 48, 1, "Loop" }, { 200, 200, 2, "" } };
    s.cubase.sections = { { 0, 32, "Intro" }, { 32, 64, "Verse" } };
    s.cubase.chains = { { "Chain 1", true, { 0, 1, 1 } } };
    s.cubase.track(bass)->follow = 3;
    const Json time = ask("project")["time"];
    CHECK(time["tempo_changes"].dump() == "[[1,1,100],[9,1,100,\"ramp\"],[11,1,80]]" && time["time_signature_changes"].dump() == "[[1,\"4/4\"],[17,\"7/8\"],[18,\"4/4\"]]");
    CHECK(time["chords"].intOr(0) == 2 && time["arranger_sections"].intOr(0) == 2);

    const Json all = ask("song");
    CHECK(all["markers"].dump() == "[{\"marker\":1,\"name\":\"Intro\",\"from\":[1,1]},{\"marker\":1,\"cycle\":true,\"name\":\"Loop\",\"from\":[5,1],\"to\":[13,1]},{\"marker\":2,\"from\":[51,1.5]}]");
    CHECK(all["chords"].dump() == "[[1,1,\"Am\"],[10,1,\"G/B\"]]");
    CHECK(all["follow_chords"].dump() == "[{\"track\":\"" + s.track("Bass") + "\",\"name\":\"Bass\",\"follows\":\"root\"}]");
    CHECK(all["arranger"].dump() == "{\"on\":false,\"sections\":[{\"section\":1,\"name\":\"Intro\",\"from\":[1,1],\"to\":[9,1]},{\"section\":2,\"name\":\"Verse\",\"from\":[9,1],\"to\":[17,1]}],"
                                    "\"chains\":[{\"name\":\"Chain 1\",\"active\":true,\"plays\":[1,2,2]}]}");

    const Json some = ask("song", "{'from_bar':10,'to_bar':12}");
    CHECK(some["tempo"].numberOr(0) == 90 && some["tempo_changes"].dump() == "[[11,1,80]]" && some["markers"].items().size() == 1 && some["chords"].items().size() == 1);
    CHECK(ask("song", "{'from_bar':9,'to_bar':9}")["chords"].dump() == "[[1,1,\"Am\"]]");
    // by names that can be written again, whatever Cubase shows
    s.cubase.chords = { { 0, 2, 2, 0x4A }, { 4, 2, 2, 0x24A }, { 8, 10, 2, 0x224 }, { 12, 0, 0, 0 }, { 16, 2, 2, 0x348 }, { 20, 2, 7, 0x44 } };
    CHECK(ask("song", "{}")["chords"].dump() == "[[1,1,\"Dadd9\"],[2,1,\"D9\"],[3,1,\"Bbm7b5/D\"],[4,1,\"N.C.\"],[5,1,\"D7add13\"],[6,1,\"Dm/G\"]]");
    CHECK(ask("song", "{'from_bar':200}")["cannot_read"].str() == "out_of_range");

    s.cubase.tempo.clear();
    for (int i = 0; i < 40; ++i) s.cubase.tempo.push_back({ i * 4.0, 100.0 + i });
    const Json many = ask("project")["time"];
    CHECK(many["tempo_changes"].items().size() == 16 && many["more_tempo_changes"].intOr(0) == 24 && ask("song")["tempo_changes"].items().size() == 40);

    s.cubase.noGlobal = true;               // an older core: as before
    host::start(host::table());
    CHECK(ask("project")["time"]["time_signature"].str() == "4/4" && ask("song")["cannot_read"].str() == "unavailable");
}

// A large project takes a minute to open. Until then it has a name and a tempo and no tracks, and that is not an empty project.
void whileItOpens()
{
    SongWorld s;
    const auto said = [](const char* op, const char* args = "{}") {
        Request r;
        r.op = op, r.args = *Json::parse(args);
        const Work work = answer(r);
        std::optional<Reply> reply;
        while (!(reply = work())) {}
        return reply->ok ? std::string("ok") : reply->code;
    };
    CHECK(said("project") == "ok");
    s.cubase.loading = true;
    s.cubase.listed.clear();
    const size_t rows = s.cubase.rows.size();
    for (const char* op : { "context", "project", "song", "changes", "listen", "play", "put_back" }) CHECK(said(op) == code::loading);
    CHECK(said("task", "{\"key\":\"k-1\",\"steps\":[{\"kind\":\"tempo.set\",\"bpm\":90}]}") == code::loading && s.cubase.rows.size() == rows);
    CHECK(said("hello") == "ok" && said("history") != code::loading && said("done") != code::loading);
    s.cubase.loading = false;               // and one that is really empty
    s.cubase.tracks.clear();
    s.cubase.turn();
    CHECK(said("project") == "ok" && !host::projectLoads());
    s.cubase.closeProject();
    CHECK(said("project") == "ok" && !host::projectLoads());
}

void withoutProject()
{
    SongWorld s;
    s.cubase.closeProject();
    CHECK(ask("song")["why"].str() == "No project is open in this Cubase.");
}

} // namespace

void songReadTests()
{
    reading();
    whileItOpens();
    withoutProject();
}
