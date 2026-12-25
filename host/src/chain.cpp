#include "cunductor/counted.h"
#include "cunductor/own_change.h"
#include "cunductor/texts.h"
#include "chain_api.h"

#include <algorithm>
#include <cstring>

#include "cunductor/host.h"
#include "cunductor/modulation.h"
#include "internal.h"
#include "plugin_state_view.h"
#include "plugins_api.h"
#include "watched.h"
#include "cunductor/side_chain.h"
#include "cunductor/strip.h"

namespace cunductor::host {

const CuChainApi* C = nullptr;

namespace {

std::string g_missing = "Cunductor has not started";

InstalledPlugin of(const CuChainPlugin& p)
{
    return { p.identity, p.nameUtf8, p.makerUtf8, p.categoryUtf8, p.kind == CU_CHAIN_INSTRUMENT, (p.flags & CU_CHAIN_PLUGIN_IS_OFF) != 0, p.kind == CU_CHAIN_MODULATOR };
}

Words lostWith(uint32_t flags)
{
    const struct { uint32_t flag; Words what; } kParts[] = {
        { CU_CHAIN_SLOT_MISSING, say("its settings (plug-in not installed)") },
        { CU_CHAIN_SLOT_AUTOMATED, say("its automation") },
        { CU_CHAIN_SLOT_EXTRA_OUTPUTS, say("its further outputs with their channels") },
        { CU_CHAIN_SLOT_SIDECHAINED, say("what is sent into its side-chain") },
        { CU_CHAIN_SLOT_SIDECHAIN_ON, say("its side-chain switch") },
        { CU_CHAIN_SLOT_QUICK_CONTROLS, say("its Quick Controls on the track") },
        { CU_CHAIN_SLOT_MODULATED, say("its modulators") },
        { CU_CHAIN_SLOT_MODULATES, say("what it modulates") },
        { CU_CHAIN_SLOT_ROUTED, say("its pin routing") },
    };
    Words s;
    for (const auto& p : kParts)
        if (flags & p.flag) s = s.empty() ? p.what : say(texts::kComma, s, p.what);
    return s;
}

// What goes with the plug-in and cannot be set again.
uint32_t forGood(uint32_t flags)
{
    flags &= ~(uint32_t)CU_CHAIN_SLOT_AUTOMATED;
    if (modulatorsMissing().empty()) flags &= ~(uint32_t)(CU_CHAIN_SLOT_MODULATED | CU_CHAIN_SLOT_MODULATES);
    return sideChainMissing().empty() ? flags & ~(uint32_t)(CU_CHAIN_SLOT_SIDECHAINED | CU_CHAIN_SLOT_SIDECHAIN_ON) : flags;
}

} // namespace

void startChain(const CuHost* h)
{
    C = cuGetChainApi(h);
    g_missing.clear();
    if (!C) g_missing = "the Cubays core cannot load plug-ins in this Cubase version";
#define NEED(fn) \
    if (C && !CU_SVC_HAS_FN(CuChainApi, C, fn)) { C = nullptr; g_missing = "the plug-in loading of this Cubays core has no " #fn; }
    NEED(find)
    NEED(plugin)
    NEED(slotCount)
    NEED(slot)
    NEED(load)
    NEED(remove)
    NEED(sendCount)
    NEED(send)
    NEED(setSend)
    NEED(output)
    NEED(setOutput)
    NEED(destinations)
    NEED(mixHistory)
#undef NEED
    mixPending();       // the first question after Cubase's start only sets it up
}

std::string chainMissing() { return g_missing; }

ChainWritten chainWritten(int status)
{
    using How = ChainWritten::How;
    switch (status) {
    case CU_CHAIN_OK:
    case CU_CHAIN_NOT_HELD: return { How::Done, {} };
    case CU_CHAIN_CANNOT_TELL: return { How::CannotTell, say("Cubase does not say what is there now") };
    case CU_CHAIN_STATE_LOST: return { How::NoSettings, say("the plug-in was loaded, but did not take its settings") };
    case CU_CHAIN_LOAD_FAILED: return { How::Emptied, say("Cubase could not start the plug-in") };
    case CU_CHAIN_DIALOG_OPEN: return { How::NotNow, say("a dialog is open in Cubase") };
    case CU_CHAIN_RECORDING: return { How::NotNow, say("Cubase is recording") };
    case CU_CHAIN_BUSY: return { How::NotNow, say("a menu or a list is open in Cubase, or it is still busy with the last change") };
    case CU_CHAIN_GONE:
    case CU_CHAIN_OTHER_PROJECT: return { How::Refused, say("the mixer channel is not there any more") };
    case CU_CHAIN_NO_SLOT: return { How::Refused, say("this mixer channel has no such slot") };
    case CU_CHAIN_NO_PLUGIN: return { How::Refused, say("the plug-in is not installed") };
    case CU_CHAIN_WRONG_KIND: return { How::Refused, say("an instrument goes into the instrument slot and an effect into an insert") };
    case CU_CHAIN_PLUGIN_OFF: return { How::Refused, say("the plug-in is switched off in Cubase's Plug-in Manager") };
    case CU_CHAIN_PLUGIN_LIMIT: return { How::Refused, say("this Cubase allows no further one of this plug-in") };
    case CU_CHAIN_SLOT_CHANGED: return { How::Refused, say("another plug-in is in this slot now") };
    case CU_CHAIN_FROZEN: return { How::Refused, say("the track is frozen") };
    case CU_CHAIN_NOT_ALLOWED: return { How::Refused, say("Cubase does not offer this destination here") };
    case CU_CHAIN_AMBIGUOUS: return { How::Refused, say("more than one destination has this name") };
    case CU_CHAIN_OUT_OF_RANGE: return { How::Refused, say("the level is outside what the send can do") };
    case CU_CHAIN_DEACTIVATED: return { How::Refused, say("the plug-in is deactivated or its track is disabled, so it has to be switched on in Cubase first") };
    case CU_CHAIN_UNCHANGED: return { How::Refused, say("Cubase did not do it") };
    default: return { How::Refused, say("Cubase did not take it ({0})", status) };
    }
}

std::vector<InstalledPlugin> pluginsOf(const std::string& words, uint32_t kind)
{
    const int n = C ? C->find(words.c_str(), kind, nullptr, 0) : 0;
    if (n <= 0) return {};
    std::vector<CuChainPlugin> all((size_t)n);
    all.resize((size_t)std::clamp(C->find(words.c_str(), kind, all.data(), n), 0, n));
    std::vector<InstalledPlugin> out;
    for (const CuChainPlugin& p : all) out.push_back(of(p));
    return out;
}

std::vector<InstalledPlugin> findInstalled(const std::string& words, bool instruments) { return pluginsOf(words, instruments ? CU_CHAIN_INSTRUMENT : CU_CHAIN_EFFECT); }

std::optional<InstalledPlugin> installed(const std::string& identity)
{
    CuChainPlugin p{};
    if (!C || C->plugin(identity.c_str(), &p) != CU_CHAIN_OK) return std::nullopt;
    return of(p);
}

std::optional<Slot> readSlot(uint64_t channel, int slot)
{
    CuChainSlot s{ sizeof s };
    if (!C || !channel || C->slot(channel, slot, &s) != CU_CHAIN_OK) return std::nullopt;
    if (!s.device) return Slot{};
    return Slot{ plugins::known(s.device), s.identity, s.nameUtf8, (s.flags & CU_CHAIN_SLOT_ON) != 0, (s.flags & CU_CHAIN_SLOT_BYPASSED) != 0,
                 (s.flags & CU_CHAIN_SLOT_MISSING) != 0, lostWith(s.flags), lostWith(forGood(s.flags)), (s.flags & CU_CHAIN_SLOT_AUTOMATED) != 0 };
}

int insertSlots(uint64_t channel) { return C && channel ? std::max(C->slotCount(channel, nullptr), 0) : 0; }

std::vector<int> pluginSlots(uint64_t channel)
{
    std::vector<int> all;
    for (int i = kInstrumentSlot, n = insertSlots(channel); i < n; ++i) all.push_back(i);
    for (int i = 0, n = modulatorSlots(channel); i < n; ++i) all.push_back(kModulatorSlot + i);
    return all;
}

std::optional<int> slotOf(uint64_t channel, uint64_t device)
{
    for (const int i : pluginSlots(channel))
        if (const auto s = readSlot(channel, i); s && s->device == device) return i;
    return std::nullopt;
}

ChainWritten loadPlugin(uint64_t channel, int slot, const PluginLoad& want, bool tryOnly)
{
    if (!C) return { ChainWritten::How::Refused, g_missing };
    CuChainLoad load{ sizeof load };
    CuChainLoaded now{ sizeof now };
    load.flags = (want.on ? 0u : (uint32_t)CU_CHAIN_LOAD_OFF) | (want.bypassed ? (uint32_t)CU_CHAIN_LOAD_BYPASSED : 0u) | (tryOnly ? (uint32_t)CU_CHAIN_CHECK_ONLY : 0u);
    load.replaces = plugins::standing(want.replaces);
    want.identity.copy(load.identity, sizeof load.identity - 1);
    CuPluginStateView state{};
    if (want.state) load.state = &(state = viewOf(*want.state));
    std::optional<OwnChange> change;
    if (!tryOnly) change.emplace(Own{ .what = Own::What::Slot, .channel = channel });
    const int status = C->load(H, channel, slot, &load, &now);
    ChainWritten w = chainWritten(status);
    if (status == CU_CHAIN_WRONG_KIND && slot >= kGateSlot && !isModulatorSlot(slot)) w.why = say("it does not fit this place of the channel strip");
    using How = ChainWritten::How;
    const bool loaded = w.how == How::Done || w.how == How::NoSettings || w.how == How::CannotTell;
    if (!tryOnly && want.again && loaded && now.device && now.device != load.replaces) plugins::isBack(want.again, now.device);
    w.device = plugins::known(now.device);
    if (change) change->own.device = w.device;
    if (!tryOnly && w.how != ChainWritten::How::NotNow) log("load: " + (w.why.empty() ? "done" : w.why.en()) + ", " + std::to_string((int)now.ms) + " ms");
    return w;
}

ChainWritten removePlugin(uint64_t channel, int slot, uint64_t device, bool tryOnly)
{
    if (!C) return { ChainWritten::How::Refused, g_missing };
    CuChainLoaded now{ sizeof now };
    std::optional<OwnChange> change;
    if (!tryOnly) change.emplace(Own{ .what = Own::What::Slot, .channel = channel });
    ChainWritten w = chainWritten(C->remove(H, channel, slot, plugins::standing(device), tryOnly ? CU_CHAIN_CHECK_ONLY : 0, &now));
    w.device = plugins::known(now.device);
    return w;
}

bool mixPending()
{
    CuChainHistory now{ sizeof now };
    return C && C->mixHistory(H, &now) == CU_CHAIN_OK && now.pending;
}

bool turnInsert(uint64_t track, uint64_t device, InsertSwitch which, bool on)
{
    const CuTrack t = (CuTrack)(uintptr_t)track;
    const Watched watched(t);
    const CuInsert insert = insertOf(t, device);
    if (insert) {
        const OwnChange change({ .what = Own::What::Slot, .channel = channelOf(track), .device = device });
        (which == InsertSwitch::On ? H->setInsertActive : H->setInsertBypassed)(insert, on);
    }
    return insert != nullptr;
}

} // namespace cunductor::host
