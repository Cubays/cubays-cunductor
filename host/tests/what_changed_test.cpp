// The two histories and what Cunductor writes itself, on a made-up Cubase.
#include "cunductor/what_changed.h"

#include "cunductor/fake_cubase.h"
#include "cunductor/mixer.h"
#include "cunductor/own_change.h"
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

void ownWrites()
{
    struct Heard final : OwnListener {
        std::vector<Own> all;
        int open = 0;
        void before(const Own&) override { ++open; }
        void after(const Own& own) override { --open, all.push_back(own); }
    } heard;
    FakeCubase cubase;
    const uint64_t a = cubase.addTrack(C::kAudio, "A"), b = cubase.addTrack(C::kAudio, "B");
    cubase.links.push_back({ 1, { a, b } });
    listenToOwn(&heard);
    writeMix(cubase.channelOf(a), MixValue::Volume, -6, false);
    CHECK(heard.open == 0 && heard.all.size() == 1 && heard.all[0].what == Own::What::Mix && heard.all[0].channel == cubase.channelOf(a) && heard.all[0].to);
    CHECK(heard.all[0].others == std::vector<uint64_t>{ cubase.channelOf(b) });
    writeMix(cubase.channelOf(a), MixValue::Mute, 1, true);
    CHECK(heard.all.size() == 2 && readSwitches(cubase.channelOf(a))->mute && !readSwitches(cubase.channelOf(b))->mute);
    CHECK(leavesRow(cubase.channelOf(a), MixValue::Volume) && !leavesRow(cubase.channelOf(cubase.addTrack(C::kMidi, "M")), MixValue::Volume));
    listenToOwn(nullptr);
}

} // namespace

void whatChangedTests()
{
    mixerRows();
    editRows();
    ownWrites();
}
