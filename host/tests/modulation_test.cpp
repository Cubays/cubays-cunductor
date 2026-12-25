// Modulators and what they move, through the core's service of the made-up Cubase.
#include "cunductor/modulation.h"

#include <cmath>

#include "check.h"
#include "cunductor/fake_cubase.h"
#include "cunductor/host.h"
#include "cunductor/mixer.h"
#include "cunductor/parameter.h"
#include "cunductor/routing.h"

using namespace cunductor::host;

namespace {

using How = ChainWritten::How;
using Kind = ModulatedValue::Kind;

uint64_t load(FakeCubase& cubase, uint64_t channel, int slot, const char* name)
{
    for (const InstalledPlugin& k : modulatorKinds())
        if (k.name == name) return cubase.noting = 0, loadPlugin(channel, slot, { .identity = k.identity }).device;
    return 0;
}

void moves()
{
    FakeCubase cubase;
    const uint64_t bass = cubase.addTrack(FakeCubase::kAudio, "Bass"), vox = cubase.addTrack(FakeCubase::kAudio, "Vox");
    const uint64_t channel = channelOf(bass);
    CHECK(modulatorsMissing().empty() && modulatorSlots(channel) == 8 && modulatorKinds().size() == 3 && modulatorKinds()[0].modulator);
    const uint64_t lfo = load(cubase, channel, kModulatorSlot, "LFO");
    CHECK(lfo && slotOf(channel, lfo) == kModulatorSlot && modulatorNames(channel) == std::vector<std::string>{ "LFO" });

    Modulation m{ lfo, 0, { Kind::Volume, channel }, 0.25 };
    CHECK(connectModulation(m, true).how == How::NotNow);           // Cubase has yet to note the load
    cubase.noting = 0;
    CHECK(connectModulation(m, true).how == How::Done && modulationsOf(lfo).empty());
    CHECK(connectModulation(m).how == How::Done && modulationsOf(lfo) == std::vector{ m } && modulationsOn(channel) == std::vector{ m } && mixPending());
    cubase.noting = 0;
    CHECK(connectModulation(m).why == "the modulator moves this value already");
    CHECK(setModulation({ lfo, 0, { Kind::Volume, channelOf(vox) }, 0.5 }).why == "the modulator is on another track");
    m.depth = -0.5;
    m.bothWays = false;
    CHECK(setModulation(m).how == How::Done && modulationsOf(lfo)[0] == m);
    cubase.noting = 0;

    // It reads as he has set it, wherever it is at the moment.
    cubase.channel(bass).volume = -6;
    MixState s;
    CHECK(readMix(channel, MixValue::Volume, s) == MixRead::Ok && s.value == -6 && ownSetting(m.moves) == -6);
    CHECK(cutModulation(m).how == How::Done && modulationsOf(lfo).empty() && !ownSetting(m.moves));
    cubase.noting = 0;
    CHECK(cutModulation(m).why == "the modulator does not move this value");
}

void parameters()
{
    FakeCubase cubase;
    const uint64_t bass = cubase.addTrack(FakeCubase::kAudio, "Bass"), channel = channelOf(bass);
    const uint64_t echo = cubase.addInsert(bass, 0, "Echo"), lfo = load(cubase, channel, kModulatorSlot + 1, "LFO");
    cubase.noting = 0;
    CHECK(connectModulation({ lfo, 0, { Kind::Parameter, echo, FakeCubase::kParam }, 0.3 }).how == How::Done);
    ParameterPlace p;
    CHECK(findParameter(pluginId(echo), FakeCubase::kParam, p) == Found::Yes);
    const ParameterState s = readParameter(p);
    CHECK(s.value == 0.5 && s.held == 0.5 && s.modulated == false && s.text == "50 %");
    const std::optional<Slot> slot = readSlot(channel, 0);
    CHECK(slot && slot->lost == "its modulators" && slot->lostForGood.empty());
    CHECK(findPlugin(pluginId(lfo), p) == Found::Yes && p.seat == Seat::Modulator && p.number == 2 && p.track == bass);
}

void olderCore()
{
    FakeCubase cubase;
    cubase.noModulation = true;
    stop();
    start(table());
    CHECK(!modulatorsMissing().empty() && !modulatorSlots(channelOf(cubase.addTrack(FakeCubase::kAudio, "Bass"))) && modulatorKinds().empty());
}

} // namespace

void modulationTests()
{
    moves();
    parameters();
    olderCore();
}
