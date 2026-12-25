// The channel strip, the EQ, the Pre section and the side-chains of the made-up Cubase. Names, numbers, ranges and texts are those of
// Cubase 16.0.10.
#include <cubays/service_chain.h>
#include <cubays/service_plugins.h>

#include <cmath>
#include <set>

#include "cunductor/modulation.h"
#include "cunductor/strip.h"
#include "fake_state.h"

namespace cunductor::host {
namespace {

using Device = FakeCubase::Device;
using Param = FakeCubase::Param;
using Installed = FakeCubase::Installed;

constexpr int kPlaces[] = { kGateSlot, kCompressorSlot, kEqSlot, kToolsSlot, kSaturatorSlot, kLimiterSlot };

std::set<std::pair<uint64_t, uint32_t>> g_gestures;

Param number(unsigned id, const char* name, const char* unit, double min, double max, double now) { return { id, name, unit, min, max, now }; }
Param choice(unsigned id, const char* name, std::vector<std::string> of, double now, const char* unit = "") { return { id, name, unit, 0, (double)of.size() - 1, now, std::move(of) }; }
Param onOff(unsigned id, const char* name, bool now) { return choice(id, name, { "Off", "On" }, now, "On/Off"); }
Param bypass(unsigned id)
{
    Param p = onOff(id, "Bypass", false);
    p.bypass = true;
    return p;
}
Param called(Param p, std::string key, bool noted = true)
{
    p.key = std::move(key);
    p.noted = noted;
    return p;
}
Param inText(Param p) { return p.behind = p.unit, p; }
// ... and some name no unit and write it all the same.
Param says(Param p, const char* behind) { return p.behind = behind, p; }
Param log(Param p) { return p.steep = true, p; }

std::vector<Param> eqParams()
{
    const std::vector<std::string> low = { "Parametric I", "Low Shelf I", "High Pass I", "High Pass II", "Parametric II", "Low Shelf II", "Low Shelf III", "Low Shelf IV" };
    const std::vector<std::string> mid = { "Parametric I", "Parametric II" };
    const std::vector<std::string> high = { "Parametric I", "High Shelf I", "Low Pass I", "Low Pass II", "Parametric II", "High Shelf II", "High Shelf III", "High Shelf IV" };
    const double freq[] = { 100, 800, 2000, 12000 }, type[] = { 5, 1, 1, 5 };
    std::vector<Param> all;
    for (unsigned b = 0; b < 4; ++b) {
        const std::string eq = "EQ " + std::to_string(b + 1) + ' ', band = "band" + std::to_string(b + 1) + ':';
        all.push_back(called(onOff(23 + b, (eq + "On").c_str(), false), band + "on"));
        all.push_back(called(choice(27 + b, (eq + "Type").c_str(), b == 0 ? low : b == 3 ? high : mid, type[b]), band + "type"));
        all.push_back(called(inText(number(31 + b, (eq + "Gain").c_str(), "dB", -24, 24, 0)), band + "gain"));
        all.push_back(called(log(inText(number(35 + b, (eq + "Freq").c_str(), "Hz", 20, 20000, freq[b]))), band + "freq"));
        all.push_back(called(number(39 + b, (eq + "Q").c_str(), "", 0, 12, 1), band + "q"));
    }
    all.push_back(called(bypass(3), "bypass"));
    for (unsigned b = 0; b < 4; ++b) {
        all.push_back(choice(10045 + b, ("Invert " + std::to_string(b + 1)).c_str(), { "Off", "On" }, 0));
        all.back().automates = all.back().noted = false;
    }
    all.push_back(onOff(0, "Reset", false));
    all.back().automates = all.back().noted = false;
    return all;
}
std::vector<Param> preParams()
{
    const std::vector<std::string> slopes = { "6 dB/Oct", "12 dB/Oct", "24 dB/Oct", "36 dB/Oct", "48 dB/Oct" };
    std::vector<Param> all = {
        called(inText(number(0, "PreGain", "dB", -999.9, 48, 0)), "inputGain"),
        called(onOff(1, "Phase", false), "inputPhase"),
        called(onOff(2, "LC-On", false), "lowCutOn", false),
        called(log(inText(number(3, "LC-Freq", "Hz", 20, 20000, 20))), "lowCutFreq"),
        called(onOff(4, "HC-On", false), "highCutOn", false),
        called(log(inText(number(5, "HC-Freq", "Hz", 50, 20000, 20000))), "highCutFreq"),
        called(bypass(6), "bypass"),
        called(choice(9, "LC-Slope", slopes, 4, "dB"), "lowCutSlope"),
        called(choice(10, "HC-Slope", slopes, 1, "dB"), "highCutSlope"),
        choice(8, "FastParamChange", { "Off", "On" }, 0),
    };
    all[1].automates = false;
    all.back().hidden = true;
    all.back().automates = all.back().noted = false;
    return all;
}

Installed withSideChain(Installed i) { return i.sideChain = true, i; }
Installed module(int place, const char* identity, const char* name, std::vector<Param> params)
{
    Installed i{ identity, name, "Steinberg", "Fx|Dynamics" };
    i.strip = place;
    i.params = std::move(params);
    return i;
}
std::vector<Installed> modules()
{
    return {
        module(kGateSlot, "C3B0615A2A444991B423673DEE2379A7", "Noise Gate", { number(0, "Threshold", "dB", -60, 0, -20), number(1, "Attack", "ms", 0.1, 1000, 1), number(2, "Release", "ms", 10, 1000, 150), bypass(14) }),
        module(kCompressorSlot, "E022B5972163463CBA2036708D5AF5A5", "Standard Compressor",
               { says(number(0, "Threshold", "", -60, 0, -20), " dB"), says(number(9, "Ratio", "", 1, 8, 2), ":1"), says(number(1, "Attack", "", 0.1, 100, 1), " ms"), onOff(14, "Auto Release", false), says(number(4, "MakeUp", "", 0, 24, 0), " dB"), bypass(15) }),
        module(kCompressorSlot, "7186B3CC877647BAADD5EAC0785001DF", "Tube Compressor",
               { says(number(17, "Drive", "", 1, 6, 1), " dB"), says(number(55, "Character", "", 0, 100, 0), " %"), says(number(15, "Input Gain", "", -24, 48, 0), " dB"), onOff(23, "High Ratio", false), says(number(16, "Output Gain", "", -12, 12, 0), " dB"),
                 says(number(18, "Mix", "", 0, 100, 50), " %"), choice(51, "Gain Red Reset", { "0", "1" }, 0), bypass(24) }),
        module(kToolsSlot, "464DF4539C164C03869900DF86BD887F", "DeEsser", { number(0, "Reduction", "dB", 0, 10, 4), number(1, "Threshold", "dB", -50, 0, -25), bypass(8) }),
        module(kSaturatorSlot, "59131618D1BA4F12BE0DC717C765F214", "Tube Saturation", { number(0, "Drive", "dB", 1, 12, 3), number(1, "Output", "dB", -24, 12, 0), bypass(5) }),
        module(kLimiterSlot, "C7357C68564844EE8DF77B6E303819E1", "Brickwall Limiter", { number(0, "Threshold", "dB", -20, 0, -3), number(2, "Release", "ms", 3, 1000, 5), bypass(14) }),
        module(kModulatorSlot, "10A2D66DDD605245A821F29A91CF3B71", "LFO",
               { choice(1, "Waveform", { "Sine", "Triangle", "Saw", "Pulse" }, 0), number(2, "Frequency", "Hz", 0, 30, 1), choice(3, "Note", { "4", "2", "1", "1/2", "1/4", "1/4T" }, 3), choice(4, "Sync Mode", { "Frequency", "Note" }, 1), bypass(50), onOff(101, "Retrigger", false) }),
        withSideChain(module(kModulatorSlot, "99E97C464B60431E8CD41256A4BE9956", "Envelope Follower", { number(1, "Attack", "%", 0, 100, 0), number(2, "Release", "%", 0, 100, 25), bypass(5) })),
        module(kModulatorSlot, "FA926116218E9D4EB7A6521FD796780B", "Shaper", { choice(1, "Mode", { "Loop", "One-Shot" }, 0), bypass(50) }),
    };
}

Param* paramOf(Device* d, uint32_t id)
{
    if (!d) return nullptr;
    const auto p = std::find_if(d->params.begin(), d->params.end(), [&](const Param& x) { return x.id == id; });
    return p == d->params.end() ? nullptr : &*p;
}
int find(CuDeviceId id, uint32_t param, Device*& d, Param*& p)
{
    d = deviceOf(id);
    p = paramOf(d, param);
    return !d ? CU_PPARAM_GONE : p ? CU_PPARAM_OK : CU_PPARAM_NO_PARAM;
}

} // namespace

double FakeCubase::Param::plain(double norm) const
{
    norm = std::clamp(norm, 0., 1.);
    if (!choices.empty()) return std::round(norm * max);
    return steep ? min * std::pow(max / min, norm) : min + (max - min) * norm;
}
double FakeCubase::Param::norm(double plain) const
{
    plain = std::clamp(plain, min, max);
    return steep ? std::log(plain / min) / std::log(max / min) : (plain - min) / (max - min);
}
std::string FakeCubase::Param::text(double value) const
{
    const double v = plain(value);
    if (!choices.empty()) return choices[(size_t)v];
    char buf[40];
    snprintf(buf, sizeof buf, min < -900 && v <= -200 ? "-oo" : v >= 1000 ? "%.0f" : "%.1f", std::fabs(v) < 0.05 ? 0. : v);
    return buf + behind;
}

bool hasStrip(uint64_t channel, int slot)
{
    if (slot != kPreSlot && !(isModulatorSlot(slot) && slot < kModulatorSlot + kModulators) && std::find(std::begin(kPlaces), std::end(kPlaces), slot) == std::end(kPlaces)) return false;
    const auto t = std::find_if(F->tracks.begin(), F->tracks.end(), [&](const auto& x) { return x.channel == channel; });
    return channel == 1 || (t != F->tracks.end() && t->type != CU_TRACK_MIDI && t->type != CU_TRACK_VCA);
}

// The EQ and the Pre section are there when somebody looks.
Device* stripAt(uint64_t channel, int slot)
{
    if (!hasStrip(channel, slot)) return nullptr;
    for (Device& d : F->strips)
        if (d.channel == channel && d.slot == slot) return &d;
    if (slot != kEqSlot && slot != kPreSlot) return nullptr;
    Device d{ F->next++, slot == kEqSlot ? "EQ" : "Input Filter", channel };
    d.slot = slot;
    d.identity = slot == kEqSlot ? "297BA567D83144E1AE921DEF07B41156" : "";
    d.params = slot == kEqSlot ? eqParams() : preParams();
    F->strips.push_back(std::move(d));
    return &F->strips.back();
}

Device* deviceOf(uint64_t id)
{
    for (auto* list : { &F->devices, &F->strips })
        for (Device& d : *list)
            if (d.id == id) return &d;
    return nullptr;
}

const Installed* moduleOf(const std::string& identity)
{
    static const std::vector<Installed> all = modules();
    const auto i = std::find_if(all.begin(), all.end(), [&](const Installed& m) { return m.identity == identity; });
    return i == all.end() ? nullptr : &*i;
}

double valueOf(const Device& d, uint32_t param)
{
    const Param* p = paramOf(const_cast<Device*>(&d), param);
    if (!p) return d.value;
    return p->bypass ? d.bypassed : p->norm(p->now);
}
void setValue(Device& d, uint32_t param, double norm)
{
    Param* p = paramOf(&d, param);
    if (!p) d.value = norm;
    else if (p->bypass) d.bypassed = norm >= 0.5;
    else p->now = p->plain(norm);
}

std::string stateOf(const Device& d)
{
    if (d.params.empty()) return d.state;
    std::string all;
    for (const Param& p : d.params) all += std::to_string(p.id) + '=' + std::to_string(p.now) + ';';
    return all;
}
void takeValues(Device& d, const std::string& state)
{
    for (size_t at = 0; at < state.size();) {
        const size_t eq = state.find('=', at), end = state.find(';', at);
        if (eq == std::string::npos || end == std::string::npos) return;
        if (Param* p = paramOf(&d, (uint32_t)std::stoul(state.substr(at, eq - at)))) p->now = std::stod(state.substr(eq + 1, end - eq - 1));
        at = end + 1;
    }
}

// ---- the side-chain

std::string sideChainName(const Device& d)
{
    for (const auto& t : F->tracks)
        if (t.channel == d.channel) return t.name + ": Ins. " + std::to_string(d.slot + 1) + " - " + d.name + " [Mono]";
    return {};
}
const Device* sideChainOf(int bus)
{
    const auto d = std::find_if(F->devices.begin(), F->devices.end(), [&](const Device& x) { return bus && x.sideBus == bus; });
    return d == F->devices.end() ? nullptr : &*d;
}
// The plug-in goes, and with it where these go.
void emptySideChain(const Device& d)
{
    for (auto& [id, c] : F->channels) {
        for (Send& s : c.sends)
            if (d.sideBus && s.to.kind == Destination::Kind::SideChain && s.to.bus == d.sideBus) s.to = {}, s.on = false;
        if (d.sideBus && c.output.kind == Destination::Kind::SideChain && c.output.bus == d.sideBus) c.output = {};
    }
}

namespace {

void show(const Installed& i, CuChainPlugin* out)
{
    *out = {};
    out->kind = i.strip == kModulatorSlot ? CU_CHAIN_MODULATOR : CU_CHAIN_EFFECT;
    snprintf(out->identity, sizeof out->identity, "%s", i.identity.c_str());
    snprintf(out->nameUtf8, sizeof out->nameUtf8, "%s", i.name.c_str());
    snprintf(out->makerUtf8, sizeof out->makerUtf8, "%s", i.maker.c_str());
}

int strip(CuDeviceId channel, int32_t* slots, int cap)
{
    if (!hasStrip(channel, kEqSlot)) return 0;
    for (int i = 0; slots && i < cap && i < (int)std::size(kPlaces); ++i) slots[i] = kPlaces[i];
    return (int)std::size(kPlaces);
}
int stripModulesOf(int32_t slot, CuChainPlugin* out, int cap)
{
    if (slot == kEqSlot || std::find(std::begin(kPlaces), std::end(kPlaces), slot) == std::end(kPlaces)) return CU_CHAIN_NO_SLOT;
    int n = 0;
    for (const Installed& i : modules()) {
        if (i.strip != slot) continue;
        if (out && n < cap) show(i, &out[n]);
        ++n;
    }
    return n;
}

int bypassOf(CuDeviceId channel, int32_t slot, int32_t* on)
{
    if (const int s = slotStatus(channel, slot)) return s;
    const Device* d = inSlot(channel, slot);
    *on = d && d->bypassed;
    return CU_CHAIN_OK;
}
// What both switches of a slot are refused for, in the core's order.
int mayBeSwitched(CuDeviceId channel, int32_t slot, CuDeviceId device, int32_t on, uint32_t flags)
{
    if ((on != 0 && on != 1) || (flags & ~(uint32_t)CU_CHAIN_CHECK_ONLY)) return CU_CHAIN_BAD_ARG;
    if (const int s = slotStatus(channel, slot)) return s;
    const Device* d = inSlot(channel, slot);
    return d && d->id == device ? CU_CHAIN_OK : CU_CHAIN_SLOT_CHANGED;
}
int setBypass(const CuHost*, CuDeviceId channel, int32_t slot, CuDeviceId device, int32_t on, uint32_t flags, CuChainResult* out)
{
    if (const int s = mayBeSwitched(channel, slot, device, on, flags)) return s;
    Device* d = inSlot(channel, slot);
    if (flags & CU_CHAIN_CHECK_ONLY || d->bypassed == (on != 0)) return CU_CHAIN_OK;
    if (const int s = mayWrite(true)) return s;
    d->bypassed = on != 0;
    valueNoted();
    F->moved({ { d->id, channel, 200, d->name, "Bypass", on ? 0. : 1., on ? 1. : 0., "", "", true, true } });
    if (out) out->written = 1;
    return CU_CHAIN_OK;
}

int sideChain(CuDeviceId channel, int32_t slot, CuChainDest* out, int cap, int32_t* on)
{
    if (const int s = slotStatus(channel, slot)) return s;
    const Device* d = inSlot(channel, slot);
    if (on) *on = d && d->sideBus ? (int)d->sideOn : -1;
    if (!d || !d->sideBus) return 0;
    if (out && cap > 0) {
        *out = {};
        out->kind = CU_CHAIN_DEST_SIDECHAIN;
        out->bus = d->sideBus;
        snprintf(out->nameUtf8, sizeof out->nameUtf8, "%s", sideChainName(*d).c_str());
    }
    return 1;
}
int sideChainSources(CuDeviceId channel, int32_t slot, CuChainSource* out, int cap)
{
    if (const int s = slotStatus(channel, slot)) return s;
    const Device* d = inSlot(channel, slot);
    int n = 0;
    const auto add = [&](uint64_t from, int number, bool on) {
        if (out && n < cap) out[n] = { from, number, 0, on };
        ++n;
    };
    for (const auto& t : F->tracks) {
        if (!d || !d->sideBus || !t.channel) continue;
        const FakeCubase::Channel& c = F->channels[t.channel];
        for (size_t i = 0; i < c.sends.size(); ++i)
            if (c.sends[i].to.kind == Destination::Kind::SideChain && c.sends[i].to.bus == d->sideBus) add(t.channel, (int)i, c.sends[i].on);
        if (c.output.kind == Destination::Kind::SideChain && c.output.bus == d->sideBus) add(t.channel, -1, true);
    }
    return n;
}
int setSideChain(const CuHost*, CuDeviceId channel, int32_t slot, CuDeviceId device, int32_t on, uint32_t flags, CuChainResult* out)
{
    if (const int s = mayBeSwitched(channel, slot, device, on, flags)) return s;
    Device* d = inSlot(channel, slot);
    if (!d->sideBus) return CU_CHAIN_NOT_ALLOWED;
    if (flags & CU_CHAIN_CHECK_ONLY || d->sideOn == (on != 0)) return CU_CHAIN_OK;
    if (const int s = mayWrite(true)) return s;
    d->sideOn = on != 0;
    valueNoted();
    F->moved({ { d->id, channel, 201, d->name, "Side-Chain", on ? 0. : 1., on ? 1. : 0., "", "", true, true } });
    if (out) out->written = 1;
    return CU_CHAIN_OK;
}

} // namespace

int modulatorsOf(CuChainPlugin* out, int cap)
{
    int n = 0;
    for (const Installed& i : modules())
        if (i.strip == kModulatorSlot && ++n <= cap && out) show(i, &out[n - 1]);
    return n;
}

void fakeStrip(CuChainApi& c)
{
    c.strip = strip;
    c.stripModules = stripModulesOf;
    c.bypass = bypassOf;
    c.setBypass = setBypass;
    c.sideChain = sideChain;
    c.sideChainSources = sideChainSources;
    c.setSideChain = setSideChain;
}

// ---- editing: of an instrument and of what is here; an insert goes by CuHost

void fakeEdits(CuPluginsApi& p)
{
    g_gestures.clear();
    static const auto editable = [](CuDeviceId id, uint32_t param) {
        const Device* d = deviceOf(id);
        if (!d) return (int)CU_PPARAM_GONE;
        if (d->slot >= 0 && d->params.empty()) return (int)CU_PPARAM_REFUSED;
        return d->params.empty() ? param == FakeCubase::kParam ? (int)CU_PPARAM_OK : (int)CU_PPARAM_NO_PARAM : paramOf(deviceOf(id), param) ? (int)CU_PPARAM_OK : (int)CU_PPARAM_NO_PARAM;
    };
    p.paramBeginEdit = [](const CuHost*, CuDeviceId id, uint32_t param) {
        const int s = editable(id, param);
        if (s == CU_PPARAM_OK) g_gestures.insert({ id, param });
        return s;
    };
    p.paramPerformEdit = [](const CuHost*, CuDeviceId id, uint32_t param, double v) {
        if (std::isnan(v)) return (int)CU_PPARAM_BAD_ARG;
        if (const int s = editable(id, param)) return s;
        if (!g_gestures.count({ id, param })) return (int)CU_PPARAM_REFUSED;
        Device& d = *deviceOf(id);
        const double old = valueOf(d, param);
        setValue(d, param, std::clamp(v, 0., 1.));
        const Param* p2 = paramOf(&d, param);
        if (!p2) return (int)CU_PPARAM_OK;
        valueNoted();
        if (p2->noted) F->moved({ { d.id, d.channel, 1000 + param, d.name, p2->name, old, valueOf(d, param), p2->text(old), p2->text(valueOf(d, param)), true, true } });
        return (int)CU_PPARAM_OK;
    };
    p.paramEndEdit = [](const CuHost*, CuDeviceId id, uint32_t param) { return g_gestures.erase({ id, param }) ? (int)CU_PPARAM_OK : deviceOf(id) ? (int)CU_PPARAM_REFUSED : (int)CU_PPARAM_GONE; };
    p.paramByName = [](CuDeviceId id, const char* name, uint32_t* param) {
        const Device* d = deviceOf(id);
        if (!d) return (int)CU_PPARAM_GONE;
        for (const Param& x : d->params)
            if (!x.key.empty() && x.key == name) return *param = x.id, (int)CU_PPARAM_OK;
        return (int)CU_PPARAM_UNKNOWN;
    };
    p.paramToPlain = [](CuDeviceId id, uint32_t param, double norm, double* out) {
        Device* d;
        Param* x;
        const int s = find(id, param, d, x);
        if (s == CU_PPARAM_OK) *out = x->plain(norm);
        return s;
    };
    p.paramFromPlain = [](CuDeviceId id, uint32_t param, double plain, double* out) {
        Device* d;
        Param* x;
        const int s = find(id, param, d, x);
        if (s == CU_PPARAM_OK) *out = x->norm(plain);
        return s;
    };
}

int paramAt(const Device& d, int index, CuPluginParamDesc* out)
{
    if (index < 0 || index >= (int)d.params.size()) return CU_PPARAM_NO_PARAM;
    const Param& p = d.params[(size_t)index];
    out->id = p.id;
    out->stepCount = p.choices.empty() ? 0 : (int)p.choices.size() - 1;
    out->flags = (p.automates ? 1 : 0) | (p.hidden ? 1 << 4 : 0) | (p.bypass ? 1 << 16 : 0);
    snprintf(out->titleUtf8, sizeof out->titleUtf8, "%s", p.name.c_str());
    snprintf(out->unitsUtf8, sizeof out->unitsUtf8, "%s", p.unit.c_str());
    return CU_PPARAM_OK;
}

FakeCubase::Device* FakeCubase::strip(uint64_t t, int slot) { return track(t) ? stripAt(track(t)->channel, slot) : nullptr; }

double FakeCubase::plain(uint64_t t, int slot, const std::string& param)
{
    const Device* d = strip(t, slot);
    if (!d) return NAN;
    for (const Param& p : d->params)
        if (p.name == param) return p.bypass ? d->bypassed : p.now;
    return NAN;
}

void FakeCubase::setPlain(uint64_t t, int slot, const std::string& param, double to)
{
    Device* d = strip(t, slot);
    for (Param& p : d->params)
        if (p.name == param) setValue(*d, p.id, p.norm(to));
}

uint64_t FakeCubase::addModule(uint64_t t, const std::string& called)
{
    for (const Installed& i : modules()) {
        if (i.name != called) continue;
        Device d{ next++, i.name, track(t)->channel };
        d.slot = i.strip;
        d.identity = i.identity;
        d.params = i.params;
        strips.push_back(std::move(d));
        return next - 1;
    }
    return 0;
}

} // namespace cunductor::host
