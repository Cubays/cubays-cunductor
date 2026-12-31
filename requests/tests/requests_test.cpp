#include "context_reply.h"
#include "cunductor/context_message.h"
#include "read_replies.h"
#include "steps/names.h"

#include <cstdio>
#include <cstring>

#include "check.h"
#include "cunductor/words.h"
#include "marks.h"

using namespace cunductor;

int checks = 0, failures = 0;
bool marksOnly = false;

// --marks: see marks.h. What a check compares is English there, with marks in it, so only the texts count.
int main(int argc, char** argv)
{
    if (argc > 1 && !strcmp(argv[1], "--marks")) marksOnly = true, speak(Language::Marked);
    setvbuf(stdout, nullptr, _IONBF, 0);     // what was said before a crash is seen
    host::Context c;
    c.selection = host::Selection::Track;
    c.projectName = "Song";
    c.listedTracks = 7;
    c.selectedCount = 1;
    c.selected.push_back({ "t-1", "Vox", "instrument", 5, false });
    c.plugins.inserts.push_back({ "i-1", "Frequency", 3, true, true });
    c.plugins.instrument = host::Plugin{ "p-9", "Retrologue" };
    Reply r = requests::contextReply(c);
    ContextMessage m;
    CHECK(r.ok && fromJson(r.result, m));
    CHECK(m.selection == "track" && m.projectName == "Song" && m.listedTracks == 7 && m.selectedCount == 1);
    CHECK(m.selected.size() == 1 && m.selected[0].id == "t-1" && m.selected[0].name == "Vox" && m.selected[0].type == "instrument" &&
          m.selected[0].position == 5 && !m.selected[0].enabled);
    CHECK(m.inserts.size() == 1 && m.inserts[0].id == "i-1" && m.inserts[0].name == "Frequency" && m.inserts[0].slot == 3 &&
          m.inserts[0].active && m.inserts[0].bypassed && m.instrument && m.instrument->name == "Retrologue");

    c.selection = host::Selection::Changing;        // half a state is never sent
    r = requests::contextReply(c);
    CHECK(!r.ok && r.code == code::changing);

    host::Project p;
    p.listedTracks = 90;
    p.matching = 60;
    p.nextRow = 51;
    p.tracks.push_back({ { "t-1", "Vox", "audio", 1, true }, true, c.plugins });
    p.tracks.push_back({ { "t-2", "Bus", "group", 2, true }, false, { false, {}, {} } });
    Json rows = Json::array();
    for (const host::ProjectTrack& t : p.tracks) rows.push(requests::trackRow(t));
    CHECK(requests::projectResult(p, std::move(rows)).dump() ==
          "{\"project_name\":\"\",\"listed_tracks\":90,\"matching\":60,\"next_row\":51,\"tracks\":["
          "{\"id\":\"t-1\",\"name\":\"Vox\",\"type\":\"audio\",\"position\":1,\"enabled\":true,\"selected\":true,"
          "\"instrument\":{\"id\":\"p-9\",\"name\":\"Retrologue\"},"
          "\"inserts\":[{\"id\":\"i-1\",\"slot\":3,\"name\":\"Frequency\",\"active\":true,\"bypassed\":true}]},"
          "{\"id\":\"t-2\",\"name\":\"Bus\",\"type\":\"group\",\"position\":2,\"enabled\":true,\"inserts\":null}]}");

    host::PluginDetails d;
    d.id = "p-9";
    d.name = "Retrologue";
    d.automationRead = true;
    d.total = 300;
    d.matching = 2;
    d.params.push_back({ 4000000000u, "Cutoff", 1.0 / 3, "469 Hz" });
    d.params.push_back({ 7, "On", 1, "On", 1, true, true });
    d.scale = { { 0, "20 Hz" }, { 1, "20 kHz" } };
    CHECK(requests::pluginResult(d).dump() ==
          "{\"plugin\":{\"id\":\"p-9\",\"name\":\"Retrologue\"},\"track\":null,\"automation\":{\"read\":true,\"write\":null},"
          "\"total\":300,\"matching\":2,\"left_out\":0,\"next\":null,\"parameters\":["
          "{\"id\":4000000000,\"name\":\"Cutoff\",\"value\":0.333333,\"text\":\"469 Hz\"},"
          "{\"id\":7,\"name\":\"On\",\"value\":1,\"text\":\"On\",\"steps\":1,\"read_only\":true,\"modulated\":true}],"
          "\"scale\":[[0,\"20 Hz\"],[1,\"20 kHz\"]]}");
    host::TrackNames names{ { { 11, "Vox" }, { 12, "Bus" }, { 13, "Vox" }, { 14, "vox" }, { 15, "Vox" } } };
    const auto track = [&](uint64_t t, const char* name) { return requests::trackLabel(name, names.spot(t)).en(); };
    CHECK(track(12, "Bus") == "Bus" && track(14, "vox") == "vox" && track(11, "Vox") == "Vox (1st of 3, row 1)");
    CHECK(track(13, "Vox") == "Vox (2nd of 3, row 3)" && track(15, "Vox") == "Vox (3rd of 3, row 5)" && track(99, "Vox") == "Vox (not in the track list)");
    CHECK(track(0, "").empty());        // a rack instrument without a track
    names.rows[2].number = 28;              // the number he sees says more
    CHECK(track(13, "Vox") == "Vox (2nd of 3, track 28)");
    names.rows.clear();
    for (uint64_t i = 1; i <= 23; ++i) names.rows.push_back({ i, "A" });
    CHECK(track(11, "A").starts_with("A (11th of 23,") && track(12, "A").starts_with("A (12th") && track(21, "A").starts_with("A (21st") && track(22, "A").starts_with("A (22nd"));
    host::ParameterPlace at;
    at.pluginName = "Comp";
    CHECK(requests::pluginLabel(at) == "Comp (its slot is not known)");
    at.seat = host::Seat::Insert;
    at.number = 3;
    CHECK(requests::pluginLabel(at) == "Comp (insert 3)");
    at.seat = host::Seat::Rack;
    CHECK(requests::pluginLabel(at) == "Comp (rack instrument 3)");
    at.seat = host::Seat::Instrument;
    CHECK(requests::pluginLabel(at) == "Comp (instrument)");

    deskTests();
    deskBackTests();
    deskEdgeTests();
    deskPanelTests();
    roundsTests();
    gateTests();
    historyTests();
    roundBackTests();
    changesTests();
    agreedTests();
    everythingTests();
    underCurveTests();
    trackCreateTests();
    trackKindsTests();
    partCreateTests();
    notesWriteTests();
    notesChangeTests();
    reworkTests();
    stillOursTests();
    putBackUndoneTests();
    putBackLateTests();
    backAgainTests();
    mixSetTests();
    instrumentSetTests();
    soundSetTests();
    insertTests();
    stripStepsTests();
    samplerStepTests();
    sideChainTests();
    modulatorTests();
    quickControlTests();
    channelCopyTests();
    sendSetTests();
    outputSetTests();
    insertMoveTests();
    moveOutputTests();
    midiOutTests();
    metersTests();
    showTests();
    findTests();
    commandTests();
    songTaskTests();
    hisThingsTests();
    otherProjectTests();
    readingTests();
    pointingTests();
    framedTests();
    playTests();
    listenTests();
    songStepTests();
    songPlanTests();
    songGlobalTests();
    songReadTests();
    audioStepTests();
    audioTempoTests();
    audioClipTests();
    audioCurveTests();
    audioProcessTests();
    piecesStepTests();
    audioFileTests();
    expressionStepTests();
    curveMathTests();
    curveTests();
    curveChangeTests();
    edgeTests();
    movedValuesTests();
    passedTests();
    passedAfterTests();
    languageTests();
    everyKindIsFramed();
    if (marksOnly) {
        for (const std::string& s : requests::g_unmarked) printf("not in his language: %s\n", s.c_str());
        printf("requests: %zu texts in the panel, %zu not in his language\n", requests::g_looked, requests::g_unmarked.size());
        return requests::g_unmarked.empty() && requests::g_looked > 1000 ? 0 : 1;
    }
    printf("requests: %d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
