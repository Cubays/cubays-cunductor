// Which project is active, over switches, the pause between two, saves and closes.
#include "cunductor/fake_cubase.h"
#include "cunductor/host.h"
#include "cunductor/mixer.h"
#include "cunductor/project.h"
#include "cunductor/song_part.h"
#include "cunductor/song_track.h"

#include "check.h"

using namespace cunductor::host;

namespace {

int g_told = 0;

void thereAndBack()
{
    FakeCubase cubase;
    const uint64_t song = project(), first = visit(), vox = cubase.addTrack(FakeCubase::kAudio, "Vox"), channel = channelOf(vox);
    CHECK(song && first && comesBack(song) && projectName() == "Song" && projectFile().empty());
    cubase.filed = true;
    CHECK(projectFile() == "D:\\Songs\\Song.cpr");
    cubase.saving = true;
    CHECK(projectFile().empty());
    cubase.saving = false;
    g_told = 0;
    onProjectChanged([] { ++g_told; });

    const uint64_t other = cubase.openProject("Other");
    CHECK(g_told == 1 && project() == other && other != song && comesBack(other) && projectName() == "Other" && visit() != first && !readTrack(vox));
    cubase.leaveProject();                  // the pause
    CHECK(g_told == 2 && !project() && !visit() && projectName().empty() && !comesBack(0));
    cubase.switchTo(song);
    CHECK(project() == song && visit() != first && visit() != 0 && projectName() == "Song");
    CHECK(!trackOf(channel));               // the track list comes a turn later
    cubase.turn();
    CHECK(trackOf(channel) && trackOf(channel) != vox && readTrack(trackOf(channel))->name == "Vox" && !readTrack(vox));

    cubase.closeProject();
    CHECK(!project());
    cubase.switchTo(other);
    CHECK(project() == other);
}

void savedAndReopened()
{
    FakeCubase cubase;
    const uint64_t song = cubase.openProject("Untitled1"), now = visit();
    CHECK(project() == song && projectName() == "Untitled1" && ProjectReader({}).turn() == Turn::Done);      // never saved, and nothing in it
    cubase.saving = true;
    CHECK(project() == song && projectName() == "Untitled1");
    cubase.saving = false;
    cubase.name = "Kawaii";                 // Save As
    CHECK(project() == song && visit() == now && projectName() == "Kawaii");
    const uint64_t channel = channelOf(cubase.addTrack(FakeCubase::kAudio, "Vox"));
    CHECK(cubase.reopen(song) != song && project() != song);
    cubase.turn();
    CHECK(!trackOf(channel));
}

// As without the service: the number is good until the next project.
void noAnswer()
{
    FakeCubase cubase;
    const uint64_t song = project();
    cubase.projectAnswer = FakeCubase::kBusy;       // a switch is still to be told
    CHECK(!project() && !visit());
    cubase.projectAnswer = FakeCubase::kUnavailable;
    const uint64_t mine = project(), first = visit();
    CHECK(mine && mine != song && !comesBack(mine) && first && project() == mine && visit() == first && projectName() == "Folder");
    cubase.projectAnswer = 0;
    CHECK(project() == song);

    stop();
    cubase.noProjectService = true;
    CHECK(start(table()).empty());
    const uint64_t old = project(), was = visit();
    CHECK(old && !comesBack(old) && was && projectName() == "Folder");
    cubase.openProject("Other");
    CHECK(project() != old && project() && visit() != was);
    cubase.switchTo(1);
    CHECK(project() != old);
    cubase.closeProject();
    CHECK(!project() && projectName().empty());
}

} // namespace

void activeProjectTests()
{
    thereAndBack();
    savedAndReopened();
    noAnswer();
}
