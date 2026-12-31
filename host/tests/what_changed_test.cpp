// The two histories and what Cunductor writes itself, on a made-up Cubase.
#include "cunductor/what_changed.h"

#include "cunductor/fake_cubase.h"
#include "cunductor/mixer.h"
#include "cunductor/own_change.h"
#include "cunductor/sampler.h"
#include "cunductor/song_track.h"

#include "check.h"

using namespace cunductor::host;

namespace {

using C = FakeCubase;

void mixerRows()
{
    FakeCubase cubase;
    CHECK(changesMissing().empty());
    CHECK(cubase.mixerHistoryRuns);         // from the start, before anything is written
    const uint64_t bass = cubase.addTrack(C::kAudio, "Bass");
    CHECK(writeMix(cubase.channelOf(bass), MixValue::Volume, -6, true).how == MixWrite::Done);
    const HistoryPointRef then = historyPoint();
    CHECK(then && changeRows(History::Mixer, then)->empty() && changeRows(History::Mixer)->size() == 1);
    cubase.clock += 2;                      // within the ten seconds
    cubase.fader(bass, -3);
    auto rows = changeRows(History::Mixer, then);
    CHECK(rows && rows->size() == 1 && rows->at(0).done && rows->at(0).second == 3602);
    auto moves = mixChanges(rows->at(0).row);
    CHECK(moves && moves->size() == 1 && moves->at(0).value && moves->at(0).channelName == "Bass" && moves->at(0).oldText == "-6.00 dB" && moves->at(0).nowText == "-3.00 dB");
    CHECK(moves->at(0).track == bass);
    cubase.clock += 2;                      // his own two moves are one row
    cubase.fader(bass, -1);
    CHECK(changeRows(History::Mixer, then)->size() == 1 && mixChanges(rows->at(0).row)->at(0).nowText == "-1.00 dB");
    cubase.undoMix();
    CHECK(!changeRows(History::Mixer, then)->at(0).done);
    cubase.historyFails = true;
    CHECK(!changeRows(History::Mixer, then) && !changeRows(History::Edit) && !historyPoint());
}

void editRows()
{
    FakeCubase cubase;
    const uint64_t keys = cubase.addTrack(C::kMidi, "Keys");
    cubase.addPart(keys, 0, 16, "Verse");
    cubase.edit("Delete Part", [](FakeCubase& c) { c.track("Keys")->parts.clear(); });
    uint64_t row = 0;
    CHECK(openEdit(readSong()->id).ok && renameTrack(keys, "Piano").ok && closeEdit("Rename", row).ok);
    const auto rows = changeRows(History::Edit);
    CHECK(rows && rows->size() == 2 && rows->at(0).ours && !rows->at(1).ours);
    const auto renamed = editItems(rows->at(0).row), deleted = editItems(rows->at(1).row);
    CHECK(renamed && renamed->size() == 1 && renamed->at(0).what == "track renamed" && renamed->at(0).oldName == "Keys" && renamed->at(0).name == "Piano");
    CHECK(deleted && deleted->size() == 1 && deleted->at(0).what == "part deleted" && deleted->at(0).name == "Verse");
}

// His next move of the same value is a row of its own, and the time tells ours.
void ownWrites()
{
    FakeCubase cubase;
    const uint64_t a = cubase.addTrack(C::kAudio, "A");
    cubase.clock = 24 * 60 * 60 - 1;
    CHECK(!wroteAround(cubase.clock));
    writeMix(cubase.channelOf(a), MixValue::Volume, -6, false);
    CHECK(wroteAround(cubase.clock) && wroteAround(3) && !wroteAround(30) && !wroteAround(cubase.clock - 60));
}

void samplerWrites()
{
    FakeCubase cubase;
    const uint64_t drums = cubase.addTrack(C::kSampler, "Drums");
    cubase.clock = 21 * 3600 + 15 * 60 + 3;
    uint64_t row = 0;
    CHECK(openEdit(readSong()->id).ok);
    CHECK(samplerSound(drums) && !wroteAround(cubase.clock));
    CHECK(loadSampler(drums, "hit.wav").ok);
    // Cubase can post the plug-in's defaults one second after loading a sound.
    CHECK(wroteAround(cubase.clock + 1) && !wroteAround(cubase.clock + 6));
    cubase.clock += 20;
    CHECK(setSampler(drums, { { SamplerControl::End, 90 } }).ok);
    CHECK(wroteAround(cubase.clock));
    cubase.clock += 20;
    CHECK(setSampler(drums, { { SamplerControl::Attack, 10 } }).ok);
    CHECK(wroteAround(cubase.clock));
    cubase.clock += 20;
    CHECK(samplerValue(drums, SamplerControl::End) && !wroteAround(cubase.clock));
    CHECK(closeEdit("Sampler", row).ok);
    editingRound(true);
    cubase.clock += 30;
    CHECK(wroteAround(cubase.clock - 15));
    editingRound(false);
    CHECK(wroteAround(cubase.clock - 15) && wroteAround(cubase.clock + 5) && !wroteAround(cubase.clock + 6));
}

} // namespace

void whatChangedTests()
{
    mixerRows();
    editRows();
    ownWrites();
    samplerWrites();
}
