// The core's chain service through this piece, on a made-up Cubase: slots, settings, sends and outputs.
#include "cunductor/chain.h"
#include "cunductor/fake_cubase.h"
#include "cunductor/host.h"
#include "cunductor/project.h"
#include "cunductor/routing.h"

#include "check.h"

using namespace cunductor::host;
using How = ChainWritten::How;
using C = FakeCubase;

namespace {

void install(C& c, const std::string& name, bool instrument) { c.installed.push_back({ "ID " + name, name, "Maker " + name.substr(0, 1), instrument ? "Synth" : "Fx", instrument }); }

void slots()
{
    C c;
    install(c, "Vital", true);
    install(c, "Echo", false);
    const uint64_t bass = c.addTrack(C::kInstrument, "Bass"), keys = c.addTrack(C::kMidi, "Keys");
    CHECK(chainMissing().empty() && findInstalled("", true).size() == 1 && findInstalled("maker e", false)[0].name == "Echo" && installed("ID Vital")->instrument && !installed("x"));
    CHECK(insertSlots(bass) == 16 && insertSlots(keys) == 0 && !readSlot(keys, 0) && !readSlot(keys, kInstrumentSlot) && !readSlot(bass, 16));
    CHECK(readSlot(bass, kInstrumentSlot)->device == 0);

    CHECK(loadPlugin(bass, kInstrumentSlot, { "ID Vital" }, true).how == How::Done && c.devices.empty());       // only tried
    const ChainWritten vital = loadPlugin(bass, kInstrumentSlot, { "ID Vital" });
    CHECK(vital.how == How::Done && pluginThere(vital.device) && readSlot(bass, kInstrumentSlot)->name == "Vital" && slotOf(bass, vital.device) == kInstrumentSlot);
    CHECK(!mixPending());                                       // an instrument leaves nothing in the MixConsole History
    const ChainWritten echo = loadPlugin(bass, 2, { "ID Echo", 0, false, true });
    CHECK(echo.how == How::Done && mixPending() && !readSlot(bass, 2)->on && readSlot(bass, 2)->bypassed && slotOf(bass, echo.device) == 2);
    for (int i = 0; i < 6; ++i) c.turn();
    CHECK(!mixPending() && !c.mixed);

    CHECK(loadPlugin(bass, 2, { "ID Vital", echo.device }).how == How::Refused && loadPlugin(bass, 2, { "ID Echo" }).why == "another plug-in is in this slot now");
    CHECK(loadPlugin(bass, 3, { "ID Nothing" }).why == "the plug-in is not installed");
    c.popup = 1;
    CHECK(loadPlugin(bass, 3, { "ID Echo" }).how == How::NotNow && !readSlot(bass, 3)->device);
    c.installed[1].breaks = true;
    CHECK(loadPlugin(bass, 2, { "ID Echo", echo.device }).how == How::Emptied && !readSlot(bass, 2)->device);
    CHECK(removePlugin(bass, kInstrumentSlot, vital.device).how == How::Done && !pluginThere(vital.device));
    CHECK(removePlugin(bass, kInstrumentSlot, vital.device).how == How::Refused);
}

void settings()
{
    C c;
    const uint64_t bass = c.addTrack(C::kInstrument, "Bass"), echo = c.addInsert(bass, 0, "Echo");
    c.device(bass, 0)->state = "long tail";
    c.device(bass, 0)->preset = "Hall";
    const KeptState kept = readState(echo);
    CHECK(kept && kept->presetName == "Hall" && kept->named && kept->component.size() == 9 && kept->classId == "ID Echo" && !readState(4711));
    const ChainWritten again = loadPlugin(bass, 0, { "ID Echo", echo, true, false, kept });
    CHECK(again.how == How::Done && again.device != echo && c.device(bass, 0)->state == "long tail" && c.device(bass, 0)->preset == "Hall");
    PluginState other = *kept;
    other.component = { 'x' };
    CHECK(writeState(again.device, other).empty() && c.device(bass, 0)->state == "x" && !writeState(echo, other).empty());
    c.device(bass, 0)->silent = true;
    CHECK(!readState(again.device));

    CHECK(!automationOf(again.device).records && !automationOf(again.device).follows);
    c.device(bass, 0)->writes = c.device(bass, 0)->reads = true;
    CHECK(!automationOf(again.device).records && automationOf(again.device).follows);
    c.playing = true;
    CHECK(automationOf(again.device).records);
    c.device(bass, 0)->writes = false;
    CHECK(!automationOf(again.device).records);

    CHECK(turnInsert(bass, again.device, InsertSwitch::Bypass, true) && readSlot(bass, 0)->bypassed && !turnInsert(bass, echo, InsertSwitch::Bypass, true));
    c.device(bass, 0)->automated = c.device(bass, 0)->missing = true;
    CHECK(readSlot(bass, 0)->missing && !readSlot(bass, 0)->lost.empty());
}

// One that is loaded again keeps the number by which everybody knows it, also the second time.
void again()
{
    C c;
    install(c, "Vital", true);
    const uint64_t bass = c.addTrack(C::kInstrument, "Bass"), first = loadPlugin(bass, kInstrumentSlot, { "ID Vital" }).device;
    const std::string id = pluginId(first);
    for (int i = 0; i < 2; ++i) {
        const uint64_t was = c.device(bass)->id;
        CHECK(removePlugin(bass, kInstrumentSlot, first).how == How::Done && !pluginThere(first));
        const PluginLoad back{ "ID Vital", 0, true, false, nullptr, first };
        CHECK(loadPlugin(bass, kInstrumentSlot, back, true).how == How::Done && !pluginThere(first));      // only tried
        CHECK(loadPlugin(bass, kInstrumentSlot, back).device == first && c.device(bass)->id != was && pluginThere(first));
        CHECK(readSlot(bass, kInstrumentSlot)->device == first && slotOf(bass, first) == kInstrumentSlot && pluginId(readSlot(bass, kInstrumentSlot)->device) == id && pluginName(first) == "Vital");
    }
    const uint64_t other = loadPlugin(bass, kInstrumentSlot, { "ID Vital", first }).device;       // a new one in its place
    CHECK(other != first && !pluginThere(first) && readSlot(bass, kInstrumentSlot)->device == other);
}

void routes()
{
    C c;
    const uint64_t vox = c.addTrack(C::kAudio, "Vox"), hall = c.addTrack(C::kFx, "Hall"), drums = c.addTrack(C::kGroup, "Drums"), keys = c.addTrack(C::kMidi, "Keys");
    CHECK(sendCount(vox) == 8 && sendCount(keys) == 0 && !outputOf(keys) && outputOf(vox)->name == "Stereo Out" && outputOf(vox)->kind == Destination::Kind::Output);
    const std::vector<Destination> all = destinations(vox, 0);
    CHECK(all.size() == 4 && all[2].kind == Destination::Kind::Fx && all[2].channel == hall && all[2].name == "Hall");
    CHECK(readSend(vox, 0)->to.kind == Destination::Kind::None && !readSend(vox, 8));

    CHECK(writeSend(vox, 0, { all[2], -6.0, true, true }).how == How::Done);
    const Send s = *readSend(vox, 0);
    CHECK(s.on && s.pre && s.level == -6 && s.text == "-6.00 dB" && sameDestination(s.to, all[2]) && !sameDestination(s.to, all[3]) && mixPending());
    CHECK(writeSend(vox, 0, { std::nullopt, std::nullopt, false }, true).how == How::Done && readSend(vox, 0)->on);
    CHECK(writeSend(vox, 1, { std::nullopt, std::nullopt, true }).how == How::Refused);
    CHECK(writeOutput(vox, all[3]).how == How::Done && outputOf(vox)->name == "Drums" && outputOf(vox)->channel == drums);
    CHECK(writeOutput(drums, all[3]).why == "Cubase does not offer this destination here");

    c.channel(vox).solo = true;
    ProjectReader reader{ {} };
    CHECK(reader.turn() == Turn::Done && reader.result().tracks.size() == 4);
    const auto &first = reader.result().tracks[0], &last = reader.result().tracks[3];
    CHECK(first.mix->solo && first.sends.size() == 1 && first.sends[0].first == 1 && first.sends[0].second.to.name == "Hall" && first.output->name == "Drums");
    CHECK(!last.output && last.sends.empty() && !last.mix->solo);
}

} // namespace

void chainTests()
{
    slots();
    settings();
    again();
    routes();
}
