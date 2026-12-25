#include <cubays/service_chain.h>

#include <cmath>

#include "cunductor/modulation.h"
#include "cunductor/strip.h"
#include "fake_state.h"

namespace cunductor::host {
namespace {

using Device = FakeCubase::Device;
using Kind = Destination::Kind;

constexpr int kSlots = 16;
constexpr int kNoteTurns = 6;               // about the 0.3 s of the real one

const FakeCubase::Track* trackWith(uint64_t channel)
{
    for (const auto& t : F->tracks)
        if (t.channel == channel) return &t;
    return nullptr;
}
Device* at(uint64_t channel, int slot)
{
    for (auto& d : F->devices)
        if (d.channel == channel && d.slot == slot) return &d;
    return nullptr;
}

} // namespace

int slotStatus(uint64_t channel, int slot)
{
    if (hasStrip(channel, slot)) return CU_CHAIN_OK;
    const auto* t = trackWith(channel);
    if (!t) return CU_CHAIN_GONE;
    const bool has = slot < 0 ? t->type == CU_TRACK_INSTRUMENT : t->type != CU_TRACK_MIDI && slot < kSlots;
    return has ? CU_CHAIN_OK : CU_CHAIN_NO_SLOT;
}
// What every write meets. A change that comes while Cubase has yet to note the last one is refused, or goes wrong.
int mayWrite(bool ownValues)
{
    if (F->popup) return --F->popup, CU_CHAIN_BUSY;
    if (F->recording) return CU_CHAIN_RECORDING;
    if (F->noting && !ownValues) F->mixed = true;
    F->notingSlot = !ownValues || (F->noting && F->notingSlot);
    return CU_CHAIN_OK;
}
void valueNoted()
{
    if (F->noting && F->notingSlot) F->mixed = true;
    F->noting = kNoteTurns;
    F->notingSlot = false;
}
Device* inSlot(uint64_t channel, int slot) { return slot >= kGateSlot ? stripAt(channel, slot) : at(channel, slot); }

namespace {

const FakeCubase::Installed* kind(const char* identity)
{
    for (const auto& i : F->installed)
        if (i.identity == identity) return &i;
    return moduleOf(identity);
}
void show(const FakeCubase::Installed& i, CuChainPlugin* out)
{
    *out = {};
    out->kind = i.instrument ? CU_CHAIN_INSTRUMENT : i.strip == kModulatorSlot ? CU_CHAIN_MODULATOR : CU_CHAIN_EFFECT;
    out->flags = i.off ? CU_CHAIN_PLUGIN_IS_OFF : 0;
    snprintf(out->identity, sizeof out->identity, "%s", i.identity.c_str());
    snprintf(out->nameUtf8, sizeof out->nameUtf8, "%s", i.name.c_str());
    snprintf(out->makerUtf8, sizeof out->makerUtf8, "%s", i.maker.c_str());
    snprintf(out->categoryUtf8, sizeof out->categoryUtf8, "%s", i.category.c_str());
}
int (*sourcesOf)(CuDeviceId, int32_t, CuChainSource*, int) = nullptr;
std::string lower(std::string s)
{
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}
int findPlugins(const char* text, uint32_t kinds, CuChainPlugin* out, int cap)
{
    if (kinds & CU_CHAIN_MODULATOR) return modulatorsOf(out, cap);
    int n = 0;
    for (const auto& i : F->installed) {
        if (!(kinds & (i.instrument ? CU_CHAIN_INSTRUMENT : CU_CHAIN_EFFECT)) || lower(i.name + ' ' + i.maker).find(lower(text ? text : "")) == std::string::npos) continue;
        if (out && n < cap) show(i, &out[n]);
        ++n;
    }
    return n;
}

int slotInfo(CuDeviceId channel, int32_t slot, CuChainSlot* out)
{
    if (const int s = slotStatus(channel, slot)) return s;
    const uint32_t size = out->structSize;
    *out = { size, slot };
    if (const Device* d = inSlot(channel, slot)) {
        CuChainSource any;
        const bool fed = F->devices.empty() || !d->sideBus ? false : sourcesOf(channel, slot, &any, 1) > 0;
        out->flags = (fed ? CU_CHAIN_SLOT_SIDECHAINED : 0u) | (d->sideOn ? CU_CHAIN_SLOT_SIDECHAIN_ON : 0u) | (d->on ? CU_CHAIN_SLOT_ON : 0u) | (d->bypassed ? CU_CHAIN_SLOT_BYPASSED : 0u) | (d->missing ? CU_CHAIN_SLOT_MISSING : 0u) | (d->automated ? CU_CHAIN_SLOT_AUTOMATED : 0u) | modulationFlags(d->id) | d->hangs;
        out->device = d->id;
        snprintf(out->identity, sizeof out->identity, "%s", d->identity.c_str());
        snprintf(out->nameUtf8, sizeof out->nameUtf8, "%s", d->name.c_str());
    }
    return CU_CHAIN_OK;
}
void takeOut(uint64_t id)
{
    for (FakeCubase::Track& t : F->tracks)     // as Cubase does, its curves go with it
        std::erase_if(t.curves, [&](const FakeCubase::Curve& c) { return c.kind == CU_AUTO_PARAMETER && c.device == id; });
    if (const Device* d = deviceOf(id)) emptySideChain(*d);
    std::erase_if(F->modulated, [&](const FakeCubase::Moves& m) { return m.modulator == id || m.device == id; });
    for (auto* list : { &F->devices, &F->strips }) std::erase_if(*list, [&](const Device& d) { return d.id == id; });
}
int load(const CuHost*, CuDeviceId channel, int32_t slot, const CuChainLoad* want, CuChainLoaded* out)
{
    if (const int s = slotStatus(channel, slot)) return s;
    if (slot == kEqSlot || slot == kPreSlot) return CU_CHAIN_NO_SLOT;
    const auto* i = kind(want->identity);
    if (!i) return CU_CHAIN_NO_PLUGIN;
    if (i->instrument != (slot < 0) || i->strip != (isModulatorSlot(slot) ? kModulatorSlot : slot >= kGateSlot ? slot : 0)) return CU_CHAIN_WRONG_KIND;
    if (i->off) return CU_CHAIN_PLUGIN_OFF;
    const Device* old = inSlot(channel, slot);
    if ((old ? old->id : 0) != want->replaces) return CU_CHAIN_SLOT_CHANGED;
    if (want->flags & CU_CHAIN_CHECK_ONLY) return CU_CHAIN_OK;
    if (const int s = mayWrite()) return s;
    if (old) takeOut(old->id);
    if (slot >= 0) F->noting = kNoteTurns;
    if (i->breaks) return CU_CHAIN_LOAD_FAILED;
    ++F->loads;
    Device d{ F->next++, i->name, channel, "Cutoff", 0.5 };
    d.slot = slot;
    d.generation = 100 + F->loads;
    d.identity = i->identity;
    d.state = i->starts;
    d.writes = i->writes;
    d.params = i->params;
    if (i->sideChain) d.sideBus = (int)F->next++;
    d.on = !(want->flags & CU_CHAIN_LOAD_OFF);
    d.bypassed = (want->flags & CU_CHAIN_LOAD_BYPASSED) != 0;
    const int state = want->state ? takeState(d, *want->state) : CU_PSTATE_OK;
    if (out) out->device = d.id;
    if (d.slot < 0) F->channels[d.channel].noPan = false;
    if (slot >= 0) F->moved({ { d.id, channel, 0, "", "Load " + d.name, 0, 0, "", "", false } });
    (slot >= kGateSlot ? F->strips : F->devices).push_back(std::move(d));
    return state == CU_PSTATE_OK ? CU_CHAIN_OK : CU_CHAIN_STATE_LOST;
}
int removeIt(const CuHost*, CuDeviceId channel, int32_t slot, CuDeviceId device, uint32_t flags, CuChainLoaded*)
{
    if (const int s = slotStatus(channel, slot)) return s;
    if (slot == kEqSlot || slot == kPreSlot) return CU_CHAIN_NO_SLOT;
    const Device* old = inSlot(channel, slot);
    if (!old || old->id != device) return CU_CHAIN_SLOT_CHANGED;
    if (flags & CU_CHAIN_CHECK_ONLY) return CU_CHAIN_OK;
    if (const int s = mayWrite()) return s;
    if (slot >= 0) F->moved({ { device, channel, 0, "", "Remove " + old->name, 0, 0, "", "", false } });
    takeOut(device);
    if (slot >= 0) F->noting = kNoteTurns;
    return CU_CHAIN_OK;
}

void show(const Destination& d, CuChainDest* out)
{
    *out = {};
    out->kind = d.kind == Kind::None ? CU_CHAIN_DEST_NONE : d.kind == Kind::Output ? CU_CHAIN_DEST_OUTPUT : d.kind == Kind::Group ? CU_CHAIN_DEST_GROUP : d.kind == Kind::SideChain ? CU_CHAIN_DEST_SIDECHAIN : CU_CHAIN_DEST_FX;
    out->channel = d.channel;
    out->bus = d.bus;
    snprintf(out->nameUtf8, sizeof out->nameUtf8, "%s", d.name.c_str());
}
// What went to a deleted track goes nowhere, until an Undo brings that one back.
Destination stillThere(const Destination& d)
{
    if (const Device* side = d.kind == Kind::SideChain ? sideChainOf(d.bus) : nullptr) return { d.kind, sideChainName(*side), 0, d.bus };     // it goes by its slot and track
    return d.channel <= 1 || trackWith(d.channel) ? d : Destination{};
}
std::vector<Destination> offered(uint64_t channel)
{
    std::vector<Destination> all = { {}, { Kind::Output, "Stereo Out", 1, 0 } };
    for (const auto& t : F->tracks)
        if (t.channel != channel && (t.type == CU_TRACK_GROUP || t.type == CU_TRACK_FX)) all.push_back({ F->busKind.count(t.handle) ? F->busKind[t.handle] : t.type == CU_TRACK_GROUP ? Kind::Group : Kind::Fx, t.name, t.channel, 0 });
    for (const std::string& name : F->sideChains) all.push_back({ Kind::SideChain, name, 0, F->sideChainBus });
    for (const Device& d : F->devices)
        if (d.sideBus && d.sideOn && d.channel != channel) all.push_back({ Kind::SideChain, sideChainName(d), 0, d.sideBus });
    return all;
}
int destinationsOf(CuDeviceId channel, int32_t, CuChainDest* out, int cap)
{
    if (F->popup) return CU_CHAIN_BUSY;
    const auto all = offered(channel);
    for (int i = 0; out && i < cap && i < (int)all.size(); ++i) show(all[(size_t)i], &out[i]);
    return (int)all.size();
}
// Kind and name, and the bus or the channel where two are alike.
int resolve(uint64_t channel, const CuChainDest& want, Destination& out)
{
    int n = 0;
    bool byBus = false;
    for (const Destination& d : offered(channel)) {
        CuChainDest is;
        show(d, &is);
        if (is.kind != want.kind || std::strcmp(is.nameUtf8, want.nameUtf8) || (want.channel && want.channel != is.channel) || byBus) continue;
        byBus = want.bus && want.bus == is.bus;
        out = d;
        n = byBus ? 1 : n + 1;
    }
    return n == 1 ? CU_CHAIN_OK : n ? CU_CHAIN_AMBIGUOUS : CU_CHAIN_NOT_ALLOWED;
}
bool sends(uint64_t channel)
{
    const auto* t = trackWith(channel);
    return t && t->type != CU_TRACK_MIDI && t->type != CU_TRACK_VCA;
}
int sendInfo(CuDeviceId channel, int32_t number, CuChainSend* out)
{
    if (!sends(channel) || number < 0 || number >= 8) return CU_CHAIN_NO_SLOT;
    const Send& s = F->channels[channel].sends[(size_t)number];
    out->number = number;
    out->on = s.on;
    out->pre = s.pre;
    out->levelDb = s.level;
    out->maxDb = 6.02;
    if (s.level <= -255) snprintf(out->levelUtf8, sizeof out->levelUtf8, "-oo");
    else snprintf(out->levelUtf8, sizeof out->levelUtf8, s.level == 0 ? "%.2f" : "%+.2f", s.level);
    show(stillThere(s.to), &out->destination);
    return CU_CHAIN_OK;
}
int setSend(const CuHost*, CuDeviceId channel, int32_t number, const CuChainSendEdit* want, CuChainResult*)
{
    if (!sends(channel) || number < 0 || number >= 8) return CU_CHAIN_NO_SLOT;
    Send s = F->channels[channel].sends[(size_t)number];
    if (want->which & CU_CHAIN_DESTINATION) {
        if (const int r = resolve(channel, *want->destination, s.to)) return r;
        if (s.to.kind == Kind::None) s.on = false;
    }
    if (want->which & CU_CHAIN_LEVEL && want->levelDb != CU_CHAIN_SILENCE_DB && !(want->levelDb >= -120 && want->levelDb <= 6.02)) return CU_CHAIN_OUT_OF_RANGE;
    if (want->which & CU_CHAIN_LEVEL) s.level = want->levelDb;
    if (want->which & CU_CHAIN_PRE) s.pre = want->pre != 0;
    if (want->which & CU_CHAIN_ON) s.on = want->on != 0;
    if (s.on && s.to.kind == Kind::None) return CU_CHAIN_NOT_ALLOWED;
    if (want->flags & CU_CHAIN_CHECK_ONLY) return CU_CHAIN_OK;
    if (const int r = mayWrite()) return r;
    F->channels[channel].sends[(size_t)number] = s;
    F->noting = kNoteTurns;
    F->moved({ { channel, channel, 100u + (unsigned)number, "Send " + std::to_string(number + 1), "Level", 0, s.level, "", "" } });
    return CU_CHAIN_OK;
}
int output(CuDeviceId channel, CuChainDest* out)
{
    if (!sends(channel)) return CU_CHAIN_NO_SLOT;
    show(stillThere(F->channels[channel].output), out);
    return CU_CHAIN_OK;
}
int setOutput(const CuHost*, CuDeviceId channel, const CuChainDest* want, uint32_t flags, CuChainResult*)
{
    if (!sends(channel)) return CU_CHAIN_NO_SLOT;
    Destination to;
    if (const int r = resolve(channel, *want, to)) return r;
    if (flags & CU_CHAIN_CHECK_ONLY) return CU_CHAIN_OK;
    if (const int r = mayWrite()) return r;
    F->channels[channel].output = to;
    F->noting = kNoteTurns;
    F->moved({ { channel, channel, 0, "", "Output " + to.name, 0, 0, "", "", false } });
    return CU_CHAIN_OK;
}

// ---- the order of the inserts

std::vector<uint64_t> rackOf(uint64_t channel)
{
    std::vector<uint64_t> rack(kSlots, 0);
    for (const Device& d : F->devices)
        if (d.channel == channel && d.slot >= 0) rack[(size_t)d.slot] = d.id;
    return rack;
}
void arrange(const std::vector<uint64_t>& rack)
{
    for (Device& d : F->devices)
        if (const auto at = std::find(rack.begin(), rack.end(), d.id); at != rack.end()) d.slot = (int)(at - rack.begin());
    F->noting = kNoteTurns;
}
int moveSlot(const CuHost*, CuDeviceId channel, int32_t from, int32_t to, CuDeviceId device, uint32_t flags, CuChainMoved* out)
{
    if (const int s = slotStatus(channel, 0)) return s;
    if (from < 0 || from >= kSlots || to < 0 || to >= kSlots) return CU_CHAIN_NO_SLOT;
    std::vector<uint64_t> rack = rackOf(channel);
    if (!device || rack[(size_t)from] != device) return CU_CHAIN_SLOT_CHANGED;
    if (flags & CU_CHAIN_CHECK_ONLY || from == to) return CU_CHAIN_OK;
    if (const int s = mayWrite()) return s;
    rack[(size_t)from] = 0;
    if (rack[(size_t)to]) {
        // What stands there moves to the next empty slot below, or above when there is none below.
        int gap = to;
        while (gap < kSlots && rack[(size_t)gap]) ++gap;
        if (gap == kSlots)
            for (gap = to; rack[(size_t)gap];) --gap;
        for (const int step = gap < to ? 1 : -1; gap != to; gap += step) rack[(size_t)gap] = rack[(size_t)(gap + step)];
    }
    rack[(size_t)to] = device;
    arrange(rack);
    if (out) out->crossedFader = 0;
    return CU_CHAIN_OK;
}
int orderSlots(const CuHost*, CuDeviceId channel, const CuDeviceId* devices, int32_t count, uint32_t flags, CuChainMoved*)
{
    if (const int s = slotStatus(channel, 0)) return s;
    if (count < 0 || count > kSlots) return CU_CHAIN_NO_SLOT;
    std::vector<uint64_t> want(devices, devices + count), rack = rackOf(channel);
    want.resize(kSlots, 0);
    if (!std::is_permutation(want.begin(), want.end(), rack.begin())) return CU_CHAIN_SLOT_CHANGED;
    if (flags & CU_CHAIN_CHECK_ONLY || want == rack) return CU_CHAIN_OK;
    if (const int s = mayWrite()) return s;
    arrange(want);
    return CU_CHAIN_OK;
}

// ---- where a MIDI or instrument track plays

const std::pair<uint32_t, std::string>* output(uint32_t id)
{
    for (const auto& o : F->midiOutputs)
        if (o.first == id) return &o;
    return nullptr;
}
int midiChannelStatus(CuTrack track)
{
    const auto* t = F->track(of(track));
    return !t ? CU_CHAIN_GONE : t->type == CU_TRACK_MIDI || t->type == CU_TRACK_INSTRUMENT ? CU_CHAIN_OK : CU_CHAIN_NO_SLOT;
}
void fill(uint32_t id, CuMidiPort& out)
{
    out = {};
    out.id = id;
    if (const auto* o = output(id)) snprintf(out.nameUtf8, sizeof out.nameUtf8, "%s", o->second.c_str());
}
int midiOut(CuTrack track, CuMidiOut* out)
{
    if (const int s = midiChannelStatus(track)) return s;
    const bool fixed = F->track(of(track))->type == CU_TRACK_INSTRUMENT;
    const FakeCubase::Channel& c = F->channel(of(track));
    out->flags = fixed ? CU_MIDI_OUT_FIXED : c.midiPort ? 0 : CU_MIDI_OUT_NONE;
    out->channel = c.midiChannel;
    fill(fixed ? 0 : c.midiPort, out->port);
    return CU_CHAIN_OK;
}
int midiPorts(CuTrack track, CuMidiPort* out, int cap)
{
    if (const int s = midiChannelStatus(track)) return s;
    if (F->track(of(track))->type == CU_TRACK_INSTRUMENT) return 0;
    if (F->popup) return CU_CHAIN_BUSY;
    for (int i = 0; out && i < cap && i < (int)F->midiOutputs.size(); ++i) fill(F->midiOutputs[(size_t)i].first, out[i]);
    return (int)F->midiOutputs.size();
}
int setMidiOut(const CuHost*, CuTrack track, const CuMidiPort* want, int32_t channel, uint32_t flags, CuMidiOut*)
{
    if (const int s = midiChannelStatus(track)) return s;
    if (channel != CU_MIDI_LEAVE && (channel < 0 || channel > 16)) return CU_CHAIN_OUT_OF_RANGE;
    if (want && F->track(of(track))->type == CU_TRACK_INSTRUMENT) return CU_CHAIN_WRONG_KIND;
    uint32_t port = 0;
    if (want) {
        int named = 0;
        for (const auto& o : F->midiOutputs)
            if (o.second == want->nameUtf8 && (!named || o.first == want->id)) port = o.first, ++named;
        if (!named) return CU_CHAIN_NOT_ALLOWED;
    }
    if (flags & CU_CHAIN_CHECK_ONLY) return CU_CHAIN_OK;
    if (const int s = mayWrite(true)) return s;
    FakeCubase::Channel& c = F->channel(of(track));
    if (want) c.midiPort = port;
    if (channel != CU_MIDI_LEAVE) c.midiChannel = channel;
    return CU_CHAIN_OK;
}

} // namespace

void fakeChain(CuChainApi& c)
{
    c = { CU_CHAIN_API_VERSION, sizeof c };
    c.find = findPlugins;
    c.plugin = [](const char* identity, CuChainPlugin* out) {
        const auto* i = kind(identity);
        if (i) show(*i, out);
        return i ? (int)CU_CHAIN_OK : (int)CU_CHAIN_NO_PLUGIN;
    };
    c.slotCount = [](CuDeviceId channel, int32_t*) { return slotStatus(channel, 0) == CU_CHAIN_OK ? kSlots : 0; };
    c.slot = slotInfo;
    c.load = load;
    c.remove = removeIt;
    c.sendCount = [](CuDeviceId channel) { return sends(channel) ? 8 : 0; };
    c.send = sendInfo;
    c.setSend = setSend;
    c.output = output;
    c.setOutput = setOutput;
    c.destinations = destinationsOf;
    c.mixHistory = [](const CuHost*, CuChainHistory* out) {
        out->pending = F->noting > 0;
        return (int)CU_CHAIN_OK;
    };
    c.moveSlot = moveSlot;
    c.orderSlots = orderSlots;
    c.midiOut = midiOut;
    c.midiPorts = midiPorts;
    c.setMidiOut = setMidiOut;
    c.modulatorSlots = [](CuDeviceId channel) { return hasStrip(channel, kModulatorSlot) ? kModulators : 0; };
    fakeStrip(c);
    sourcesOf = c.sideChainSources;
}

// The inserts of a track: the devices in its slots, or plain names that nothing is known about.
void fakeInserts(CuHost& h)
{
    h.insertCount = [](CuTrack t) {
        const auto* track = F->track(of(t));
        return !track ? 0 : std::any_of(F->devices.begin(), F->devices.end(), [&](const Device& d) { return d.channel == track->channel && d.slot >= 0; }) ? kSlots : (int)track->inserts.size();
    };
    h.insertAt = [](CuTrack t, int i) -> CuInsert {
        const auto* track = F->track(of(t));
        if (const Device* d = track ? at(track->channel, i) : nullptr) return (CuInsert)(uintptr_t)d->id;
        return track && i < (int)track->inserts.size() ? (CuInsert)(uintptr_t)(of(t) * 1000 + (uint64_t)i) : nullptr;
    };
    static const auto device = [](CuInsert i) -> Device* {
        const auto d = std::find_if(F->devices.begin(), F->devices.end(), [&](const Device& x) { return x.id == (uint64_t)(uintptr_t)i; });
        return d == F->devices.end() ? nullptr : &*d;
    };
    h.insertName = [](CuInsert i, char* buf, int cap) {
        const uint64_t n = (uint64_t)(uintptr_t)i;
        return copy(device(i) ? device(i)->name : F->track(n / 1000)->inserts[(size_t)(n % 1000)], buf, cap);
    };
    h.insertActive = [](CuInsert i) { return device(i) ? (int)device(i)->on : 1; };
    h.insertBypassed = [](CuInsert i) { return device(i) ? (int)device(i)->bypassed : 0; };
    h.paramBeginEdit = [](CuInsert, uint32_t) {};
    h.paramPerformEdit = [](CuInsert i, uint32_t param, double v) {
        if (device(i) && param == FakeCubase::kParam) device(i)->value = v;
    };
    h.paramEndEdit = [](CuInsert, uint32_t) {};
    static const auto turned = [](CuInsert i, bool Device::*which, unsigned tag, const char* name, int on) {
        if (F->noting) F->mixed = true;
        if (Device* d = device(i)) {
            d->*which = on != 0;
            F->moved({ { d->id, d->channel, tag, d->name, name, on ? 0. : 1., on ? 1. : 0., "", "", true, true } });
        }
        F->noting = kNoteTurns;
    };
    h.setInsertBypassed = [](CuInsert i, int on) { turned(i, &Device::bypassed, 200, "Bypass", on); };
    h.setInsertActive = [](CuInsert i, int on) { turned(i, &Device::on, 201, "On", on); };
}

uint64_t FakeCubase::addInsert(uint64_t t, int slot, const std::string& called)
{
    if (std::none_of(installed.begin(), installed.end(), [&](const Installed& i) { return i.name == called; })) installed.push_back({ "ID " + called, called, "Maker", "Fx" });
    Device d{ next++, called, track(t)->channel, "Mix", 0.5 };
    d.slot = slot;
    d.identity = std::find_if(installed.begin(), installed.end(), [&](const Installed& i) { return i.name == called; })->identity;
    const uint64_t id = d.id;
    if (std::any_of(installed.begin(), installed.end(), [&](const Installed& i) { return i.name == called && i.sideChain; })) d.sideBus = (int)next++;
    devices.push_back(std::move(d));
    return id;
}

FakeCubase::Device* FakeCubase::device(uint64_t t, int slot) { return track(t) ? at(track(t)->channel, slot) : nullptr; }

} // namespace cunductor::host
