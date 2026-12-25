// The frames around what was written, and the tracks of it, through the core's marks and view services of the made-up Cubase.
#include "cunductor/fake_cubase.h"
#include "cunductor/marks.h"
#include "cunductor/view.h"

#include "check.h"

using namespace cunductor::host;

namespace {

using Ids = std::vector<uint64_t>;

void framed()
{
    FakeCubase cubase;
    const uint64_t bass = cubase.addTrack(FakeCubase::kMidi, "Bass"), vox = cubase.addTrack(FakeCubase::kAudio, "Vox");
    const uint64_t line = cubase.addPart(bass, 0, 16, "Line"), take = cubase.addAudio(vox, 0, 8, "take");
    CHECK(mark({ { vox }, { line }, { take } }));
    CHECK(cubase.framedTracks == Ids{ vox } && (cubase.framedEvents == Ids{ line, take }));
    CHECK(mark({}) && cubase.framedTracks.empty() && cubase.framedEvents.empty());
}

void olderCore()
{
    FakeCubase cubase;
    cubase.noMarks = true;
    const uint64_t bass = cubase.addTrack(FakeCubase::kMidi, "Bass");
    const std::string said = cubase.log;
    CHECK(!mark({ { bass }, {}, {} }) && !mark({}) && !cubase.framings && cubase.log == said);
}

int g_turns = 0;

void hisSwitch()
{
    FakeCubase cubase;
    onMarksWanted([] { ++g_turns; });
    CHECK(marksWanted());                                   // on as long as he says nothing
    cubase.setMarksWanted(false);
    CHECK(!marksWanted() && g_turns == 1);
    cubase.setMarksWanted(true);
    CHECK(marksWanted() && g_turns == 2);
}

void tracksOfAll()
{
    FakeCubase cubase;
    const uint64_t drums = cubase.addTrack(FakeCubase::kMidi, "Drums"), bass = cubase.addTrack(FakeCubase::kMidi, "Bass"), vox = cubase.addTrack(FakeCubase::kAudio, "Vox");
    const uint64_t line = cubase.addPart(bass, 0, 16, "Line"), take = cubase.addAudio(vox, 0, 8, "take");
    CHECK(selectTracksOf({ { vox }, { line }, { take } }) == Sight::Done);
    CHECK((cubase.chosenTracks == Ids{ bass, vox }) && cubase.armedTracks.empty() && cubase.scrolledTo == bass);
    CHECK(selectTracksOf({ { drums, 4711 }, {}, {} }) == Sight::Done && cubase.chosenTracks == Ids{ drums } && cubase.scrolledTo == drums);
    CHECK(selectTracksOf({ { 4711 }, { 4712 }, { 4713 } }) == Sight::Gone && cubase.chosenTracks == Ids{ drums });
    cubase.viewAnswer = FakeCubase::kViewBusy;
    CHECK(selectTracksOf({ { vox }, {}, {} }) == Sight::Busy && cubase.chosenTracks == Ids{ drums });
}

} // namespace

void marksTests()
{
    framed();
    olderCore();
    hisSwitch();
    tracksOfAll();
}
