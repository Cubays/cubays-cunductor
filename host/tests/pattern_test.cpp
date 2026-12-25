// The core's pattern service through this piece.
#include "cunductor/pattern.h"

#include "check.h"
#include "cunductor/fake_cubase.h"
#include "cunductor/host.h"

using namespace cunductor::host;

void patternTests()
{
    FakeCubase cubase;
    const uint64_t drums = cubase.addTrack(FakeCubase::kInstrument, "Drums"), vox = cubase.addTrack(FakeCubase::kAudio, "Vox");
    CHECK(patternsMissing().empty() && patternEventsOf(drums).empty() && !readPattern(drums, 0) && patternEventsOf(vox).empty() && patternEventsOf(0).empty());
    Pattern p;
    p.name = "Intro", p.drum = true, p.steps = 16;
    p.lanes = { { 36, "Kick", 12, 0.5, true, 0.2, 0.01, PatternWay::Alternating, true, false, true, { { 0, 3, 100, 2, 0.5, 0.25, 0.75, -0.01 }, { 4 } } }, { 38 } };
    p.curves = { { "Cutoff", -1, 0, 3 }, { "Brightness", 74, -1, 1 } };
    cubase.track(drums)->patterns = { p };
    cubase.track(drums)->patternEvents = { { 8, 16, 0, true, false }, { 0, 4, 0, false, true } };
    const auto events = patternEventsOf(drums);
    CHECK(events.size() == 2 && events[0].start == 0 && events[0].end == 4 && events[0].selected && !events[0].muted && events[1].end == 16 && events[1].muted);
    const auto r = readPattern(drums, 0);
    CHECK(r && r->name == "Intro" && r->drum && r->steps == 16 && r->step == 0.25 && r->lanes.size() == 2 && r->lanes[1].pitch == 38 && r->lanes[1].on.empty());
    const PatternLane& k = r->lanes[0];
    CHECK(k.name == "Kick" && k.steps == 12 && k.step == 0.5 && k.fits && k.swing == 0.2 && k.offset == 0.01 && k.way == PatternWay::Alternating && k.muted && !k.solo && k.silent);
    CHECK(k.on.size() == 2 && k.on[0].length == 3 && k.on[0].repeats == 2 && k.on[0].variance == 0.5 && k.on[0].probability == 0.25 && k.on[0].gate == 0.75 && k.on[0].offset == -0.01 && k.on[1].step == 4);
    CHECK(r->curves.size() == 2 && r->curves[0].controller == -1 && r->curves[0].lane == 0 && r->curves[0].used == 3 && r->curves[1].controller == 74 && r->curves[1].name == "Brightness");
    CHECK(!readPattern(drums, 1) && !readPattern(vox, 0));
    cubase.noPatterns = true;
    stop();
    start(table());
    CHECK(!patternsMissing().empty() && patternEventsOf(drums).empty() && !readPattern(drums, 0));
}
