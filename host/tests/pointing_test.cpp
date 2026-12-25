// What he points at, through the core's view and song services of the made-up Cubase.
#include "cunductor/fake_cubase.h"
#include "cunductor/host.h"
#include "cunductor/kept_part.h"
#include "cunductor/markers.h"
#include "cunductor/pointing.h"
#include "cunductor/song.h"
#include "cunductor/song_part.h"

#include <algorithm>
#include <cmath>

#include "check.h"

using namespace cunductor::host;

namespace {

bool near(double a, double b) { return std::fabs(a - b) < 1e-5; }

} // namespace

void pointingTests()
{
    FakeCubase cubase;
    const uint64_t bass = cubase.addTrack(FakeCubase::kMidi, "Bass"), vox = cubase.addTrack(FakeCubase::kAudio, "Vox");
    const uint64_t line = cubase.addPart(bass, 64, 96, "Line"), other = cubase.addPart(bass, 0, 8, "Intro");
    cubase.addNote(line, { 66, 2, 48, 90, 0, true });
    cubase.addNote(line, { 64, 1, 50, 90, 0, true });
    cubase.addNote(line, { 70, 1, 50, 90, 0, false });
    cubase.addNote(other, { 0, 1, 50, 90, 0, true });       // left over from an editor that is closed

    Pointing p = readPointing();
    CHECK(p.complete && p.cursor == 0 && p.locators && !p.cycle && !p.range && !p.editorRange && p.editedParts.empty() && !p.notes.count && !p.parts.count && !p.audio.count);
    CHECK(readMarkers().empty());

    cubase.cursor = 32;
    cubase.left = 96;                                   // turned round
    cubase.right = 64;
    cubase.cycle = true;
    cubase.his.range = { 64, 80 };
    for (int i = 0; i < 70; ++i) cubase.his.rangeTracks.push_back(i % 2 ? vox : bass);
    cubase.his.editedParts = { line };
    cubase.his.editorRange = { 65, 66 };
    cubase.part(other)->selected = cubase.part(line)->selected = true;
    cubase.addAudio(vox, 200, 201, "not selected");
    for (int i = 0; i < 40; ++i) cubase.audio(cubase.addAudio(vox, 61.0 + i, 62.0 + i, "take"))->selected = true;
    p = readPointing();
    CHECK(p.cursor == 32 && p.locators->start == 64 && p.locators->end == 96 && p.cycle);
    CHECK(p.range->start == 64 && p.range->end == 80 && p.rangeTracks.size() == 70 && p.rangeTracks[0] == bass && p.rangeTracks[69] == vox);
    CHECK(p.editorRange->start == 65 && p.editedParts == std::vector<uint64_t>{ line } && p.notesIn.size() == 1 && p.notes.count == 2 && near(p.notes.at.start, 64) && near(p.notes.at.end, 68));
    CHECK(p.parts.count == 2 && p.parts.at.start == 0 && p.parts.at.end == 96);
    CHECK(p.audio.count == 40 && p.audioList.size() == 32 && near(p.audio.at.start, 61) && near(p.audio.at.end, 101) && p.audioList[1].track == vox && p.audioList[1].name == "take" && near(p.audioList[1].at.start, 62));
    CHECK(!cubase.his.audioLooks);                          // not one by one: with 2000 of them that takes long
    auto& all = cubase.track(vox)->audio;
    all.erase(std::next(all.begin(), 3), all.end());
    p = readPointing();
    CHECK(p.audio.count == 2 && near(p.audio.at.start, 61) && cubase.his.audioLooks == 2);

    // Several parts in one editor: the notes of each, with the part they are in.
    std::vector<uint64_t> many{ line, other };
    while (many.size() < 20) many.push_back(cubase.addPart(bass, 100, 104, "Empty"));
    cubase.his.editedParts = many;
    p = readPointing();
    CHECK(p.editedParts == many && p.notes.count == 3 && near(p.notes.at.start, 0) && near(p.notes.at.end, 68));
    CHECK(p.notesIn.size() == 2 && p.notesIn[0].part == line && p.notesIn[0].count == 2 && p.notesIn[1].part == other && p.notesIn[1].count == 1);

    // One that was taken out and written again is the part he had.
    const auto kept = KeptPart::of(line);
    CHECK(kept && openEdit(project()).ok && deletePart(line).ok && kept->writeAgain(bass).ok);
    uint64_t row = 0;
    CHECK(closeEdit("Back", row).ok && !cubase.part(line));
    cubase.his.editedParts = { std::max_element(cubase.track(bass)->parts.begin(), cubase.track(bass)->parts.end(), [](const auto& a, const auto& b) { return a.first < b.first; })->first };
    p = readPointing();
    CHECK(p.editedParts == std::vector<uint64_t>{ line } && p.notesIn.size() == 1 && p.notesIn[0].part == line && p.notes.count == 2);

    cubase.markers = { { 0, 0, 1, "Intro" }, { 32, 64, 1, "Chorus", true } };
    const auto markers = readMarkers();
    CHECK(markers.size() == 2 && markers[0].name == "Intro" && !markers[0].cycle && !markers[0].selected);
    CHECK(markers[1].cycle && markers[1].selected && markers[1].number == 1 && markers[1].end == 64);

    cubase.his.rangeFails = true;
    p = readPointing();
    CHECK(!p.complete && !p.range && p.editorRange && p.audio.count == 2);
    cubase.his.rangeFails = false;
    cubase.his.audioGone = true;
    p = readPointing();
    CHECK(!p.complete && p.range && !p.audio.count);
    cubase.his.audioGone = false;

    cubase.leaveProject();
    p = readPointing();
    CHECK(!p.complete && !p.cursor && !p.range && !p.audio.count && readMarkers().empty());
}

void pointingOldCoreTests()
{
    FakeCubase cubase;
    stop();
    cubase.oldView = true;
    CHECK(start(table()).empty());
    cubase.his.range = { 64, 80 };
    const Pointing p = readPointing();
    CHECK(!p.complete && !p.range && p.cursor == 0);
}
