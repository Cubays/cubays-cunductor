#include "cunductor/parameter.h"

#include <cubays/service_mixer_history.h>

#include <algorithm>
#include <memory>

#include "cunductor/modulation.h"
#include "cunductor/own_change.h"
#include "plugins_api.h"
#include "text.h"
#include "text_value.h"
#include "tracks.h"
#include "watched.h"

namespace cunductor::host {
namespace {

constexpr int32_t kIsReadOnly = 1 << 1, kIsHidden = 1 << 4, kIsBypass = 1 << 16;      // Steinberg::Vst::ParameterInfo::ParameterFlags

CuTrack trackOf(const ParameterPlace& p) { return (CuTrack)(uintptr_t)p.track; }

// The insert of the open gesture; NULL = an instrument, a modulator or something of the channel strip. Its track is watched until the gesture ends.
struct Gesture {
    CuInsert insert = nullptr;
    bool watched = false;
    std::unique_ptr<OwnChange> change;
} g_gesture;

// By its kind; Unknown = an insert or an instrument.
Seat seatOf(uint64_t plugin)
{
    switch (plugins::kind(plugin)) {
    case CU_PDEV_CHANNEL_EQ: return Seat::Eq;
    case CU_PDEV_CHANNEL_PRE: return Seat::Pre;
    case CU_PDEV_CHANNEL_STRIP: return Seat::Strip;
    case CU_PDEV_MODULATOR: return Seat::Modulator;
    default: return Seat::Unknown;
    }
}

void findSeat(ParameterPlace& p)
{
    if (p.seat = seatOf(p.plugin); p.seat != Seat::Unknown) {
        if (p.seat == Seat::Modulator) p.number = slotOf(channelOf(p.track), p.plugin).value_or(kModulatorSlot - 1) - kModulatorSlot + 1;
        return;
    }
    const std::vector<CuDeviceId> rack = plugins::rackInstruments();    // first: a track that shows one of its outputs has it as its instrument
    if (const auto it = std::find(rack.begin(), rack.end(), p.plugin); it != rack.end()) {
        p.seat = Seat::Rack;
        p.number = (int)(it - rack.begin()) + 1;
    } else if (p.track && plugins::instrumentOf(trackOf(p)) == p.plugin) {
        p.seat = Seat::Instrument;
    } else if (p.track) {
        const Watched watched(trackOf(p));
        if (insertOf(trackOf(p), p.plugin, &p.number)) p.seat = Seat::Insert;
    }
}

Found locate(uint64_t plugin, ParameterPlace& out)
{
    out = {};
    if (!plugins::alive(plugin)) return Found::Gone;
    out.plugin = plugin;
    out.generation = plugins::generation(out.plugin);
    out.pluginName = plugins::name(out.plugin);
    if (CuTrack t = plugins::trackOf(out.plugin)) {
        out.track = (uint64_t)(uintptr_t)t;
        out.trackName = trackName(t);
    }
    findSeat(out);
    return Found::Yes;
}

void put(ParameterPlace& out, int index, const CuPluginParamDesc& d)
{
    out.param = d.id;
    out.index = index;
    out.paramName = d.titleUtf8;
    out.steps = d.stepCount;
    out.unit = d.unitsUtf8;
    out.readOnly = (d.flags & kIsReadOnly) != 0;
    out.hidden = (d.flags & kIsHidden) != 0;
    out.bypass = (d.flags & kIsBypass) != 0;
}

Found locate(uint64_t plugin, uint32_t param, ParameterPlace& out)
{
    if (const Found f = locate(plugin, out); f != Found::Yes) return f;
    out.param = param;
    const int count = plugins::paramCount(out.plugin);
    CuPluginParamDesc d;
    for (int i = 0; i < count; ++i) {
        if (!plugins::param(out.plugin, i, d) || d.id != param) continue;
        put(out, i, d);
        return Found::Yes;
    }
    return Found::NoParam;
}

} // namespace

Found findParameter(std::string_view pluginId, uint32_t param, ParameterPlace& out)
{
    if (const uint64_t plugin = g_pluginIds.find(pluginId)) return locate(plugin, param, out);
    out = {};
    return g_pluginIds.isOld(pluginId) ? Found::OldId : Found::UnknownId;
}

Found findPlugin(std::string_view pluginId, ParameterPlace& out)
{
    if (const uint64_t plugin = g_pluginIds.find(pluginId)) return locate(plugin, out);
    out = {};
    return g_pluginIds.isOld(pluginId) ? Found::OldId : Found::UnknownId;
}

std::vector<ParameterPlace> parametersOf(uint64_t plugin)
{
    ParameterPlace place;
    if (locate(plugin, place) != Found::Yes) return {};
    std::vector<ParameterPlace> all;
    CuPluginParamDesc d;
    for (int i = 0, n = plugins::paramCount(plugin); i < n; ++i)
        if (plugins::param(plugin, i, d)) put(place, i, d), all.push_back(place);
    return all;
}

std::optional<uint32_t> parameterCalled(uint64_t plugin, const char* name) { return plugins::named(plugin, name); }

bool findAgain(ParameterPlace& p)
{
    ParameterPlace now;
    if (locate(p.plugin, p.param, now) != Found::Yes || now.pluginName != p.pluginName || now.paramName != p.paramName || !now.track != !p.track) return false;
    p.track = now.track;
    p.index = now.index;
    p.generation = now.generation;
    return true;
}

bool inItsSeat(const ParameterPlace& p)
{
    if (p.seat != Seat::Insert) return true;
    const Watched watched(trackOf(p));
    const CuInsert ins = p.number <= H->insertCount(trackOf(p)) ? H->insertAt(trackOf(p), p.number - 1) : nullptr;
    return ins && plugins::ofInsert(ins) == p.plugin;
}

ParameterState readParameter(const ParameterPlace& p)
{
    ParameterState s;
    s.there = plugins::alive(p.plugin) && plugins::trackOf(p.plugin) == trackOf(p);
    if (!s.there) return s;
    // The generation can stay the same over a reload of the plug-in, so the name has to agree too.
    CuPluginParamDesc d;
    if (plugins::param(p.plugin, p.index, d) && d.id == p.param && p.paramName == d.titleUtf8) s.generation = plugins::generation(p.plugin);
    s.value = plugins::value(p.plugin, p.param);
    s.held = plugins::held(p.plugin, p.param);
    s.modulated = plugins::modulated(p.plugin, p.param);
    if (s.modulated.value_or(false))
        if (const std::optional<double> own = ownSetting({ ModulatedValue::Kind::Parameter, p.plugin, p.param })) s.value = s.held = own, s.modulated = false;
    if (s.value) s.text = parameterText(p, *s.value);
    if (const auto a = plugins::automation(p.plugin)) {
        s.automationRead = a->readEnabled != 0;
        s.automationWrite = a->writeEnabled != 0 || a->writeActive != 0;
    }
    return s;
}

std::string parameterText(const ParameterPlace& p, double normalized)
{
    return withUnit(plugins::text(p.plugin, p.param, normalized), p.unit);
}

TextValue valueForText(const ParameterPlace& p, const std::string& text)
{
    TextSource s;
    s.shown = [&](double v) { return parameterText(p, v); };
    s.convert = [&](const std::string& t) { return plugins::fromText(p.plugin, p.param, t); };
    s.steps = p.steps;
    return findValue(s, text);
}

bool beginEdit(const ParameterPlace& p)
{
    g_gesture = {};
    const bool modulated = ownSetting({ ModulatedValue::Kind::Parameter, p.plugin, p.param }).has_value();
    g_gesture.change = std::make_unique<OwnChange>(Own{ .what = Own::What::Parameter, .channel = channelOf(p.track), .device = p.plugin, .modulated = modulated });
    if (plugins::instrumentOf(trackOf(p)) == p.plugin || !p.track || seatOf(p.plugin) != Seat::Unknown) return plugins::beginEdit(p.plugin, p.param);
    g_gesture.watched = trackOf(p) != H->activeTrack() && H->trackWatch(trackOf(p), 1) > 0;
    g_gesture.insert = insertOf(trackOf(p), p.plugin);
    if (g_gesture.insert) H->paramBeginEdit(g_gesture.insert, p.param);
    else return plugins::beginEdit(p.plugin, p.param);      // a rack instrument whose output is not the first thing on this track
    return true;
}

bool performEdit(const ParameterPlace& p, double normalized)
{
    if (g_gesture.change) g_gesture.change->own.to = normalized;
    if (!g_gesture.insert) return plugins::performEdit(p.plugin, p.param, normalized);
    H->paramPerformEdit(g_gesture.insert, p.param, normalized);
    return true;
}

bool endEdit(const ParameterPlace& p)
{
    bool ok = true;
    if (g_gesture.insert) H->paramEndEdit(g_gesture.insert, p.param);
    else ok = plugins::endEdit(p.plugin, p.param);
    if (g_gesture.watched) H->trackWatch(trackOf(p), 0);
    g_gesture = {};
    return ok;
}

void resetMergeWindow()
{
    const CuMixerHistoryApi* api = cuGetMixerHistoryApi(H);
    if (api && CU_SVC_HAS_FN(CuMixerHistoryApi, api, resetMergeWindow)) api->resetMergeWindow();
}

bool showEditor(const ParameterPlace& p)
{
    if (!CU_HOST_HAS_FN(H, showInsertEditor) || !p.track || !plugins::alive(p.plugin)) return false;
    const Watched watched(trackOf(p));
    const CuInsert ins = insertOf(trackOf(p), p.plugin);
    if (ins) H->showInsertEditor(ins, 1);
    return ins != nullptr;
}

uint64_t selectedTrack()
{
    return (uint64_t)(uintptr_t)H->activeTrack();
}

} // namespace cunductor::host
