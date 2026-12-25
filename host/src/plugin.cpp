#include "cunductor/plugin.h"

#include <algorithm>

#include "cunductor/modulation.h"
#include "plugins_api.h"
#include "cunductor/slice.h"
#include "text.h"
#include "tracks.h"

namespace cunductor::host {
namespace {

// Steinberg::Vst::ParameterInfo::ParameterFlags
constexpr int32_t kCanAutomate = 1 << 0, kIsReadOnly = 1 << 1, kIsHidden = 1 << 4;
constexpr int kMostSteps = 128;         // a longer list of choices is shown like a continuous scale
constexpr int kScalePoints = 20;

std::string shown(CuDeviceId id, const CuPluginParamDesc& d, double v)
{
    return withUnit(plugins::text(id, d.id, v), d.unitsUtf8);
}

} // namespace

Turn PluginReader::begin()
{
    device_ = g_pluginIds.find(query_.id);
    if (!device_) return g_pluginIds.isOld(query_.id) ? Turn::OldId : Turn::UnknownId;
    if (!plugins::alive(device_)) return Turn::Gone;
    session_ = session();
    out_.id = query_.id;
    out_.name = plugins::name(device_);
    out_.generation = plugins::generation(device_);
    out_.total = plugins::paramCount(device_);
    if (auto a = plugins::automation(device_)) {
        out_.automationRead = a->readEnabled != 0;
        out_.automationWrite = a->writeEnabled != 0;
    }
    if (CuTrack t = plugins::trackOf(device_)) {
        const std::vector<TrackRow> all = readRows();
        const auto at = std::find_if(all.begin(), all.end(), [&](const TrackRow& r) { return r.track == t; });
        if (at != all.end()) out_.track = describe(all, (size_t)(at - all.begin()));
    }
    cursor_ = 0;
    return out_.total ? Turn::Again : Turn::NoParams;
}

Turn PluginReader::turn()
{
    if (cursor_ < 0)
        if (Turn t = begin(); t != Turn::Again) return t;
    if (session_ != session()) return Turn::Changed;
    if (!plugins::alive(device_)) return Turn::Gone;
    if (plugins::generation(device_) != out_.generation || plugins::paramCount(device_) != out_.total) return Turn::Changed;

    Slice slice;
    for (; cursor_ < out_.total; ++cursor_) {
        if (slice.over()) return Turn::Again;
        CuPluginParamDesc d;
        if (!plugins::param(device_, cursor_, d)) return Turn::Changed;
        if (query_.param ? d.id != *query_.param : !hasWords(d.titleUtf8, query_.find)) continue;
        // JUCE plug-ins list more than 2000 "MIDI CC" parameters this way, which nobody can see.
        if (!query_.param && !query_.all && ((d.flags & kIsHidden) || !(d.flags & kCanAutomate))) {
            ++out_.leftOut;
            continue;
        }
        if (++out_.matching < query_.first) continue;
        if ((int)out_.params.size() == query_.max) {
            if (!out_.next) out_.next = out_.matching;
            continue;
        }
        const bool modulated = plugins::modulated(device_, d.id).value_or(false);
        const std::optional<double> own = modulated ? ownSetting({ ModulatedValue::Kind::Parameter, device_, d.id }) : std::nullopt;
        const std::optional<double> v = own ? own : plugins::value(device_, d.id);
        if (!v) return Turn::Changed;
        out_.params.push_back({ d.id, d.titleUtf8, *v, shown(device_, d, *v), d.stepCount, (d.flags & kIsReadOnly) != 0, modulated });
        if (!query_.param) continue;
        const int points = d.stepCount > 0 && d.stepCount <= kMostSteps ? d.stepCount : kScalePoints;
        for (int i = 0; i <= points; ++i) out_.scale.push_back({ (double)i / points, shown(device_, d, (double)i / points) });
        return Turn::Done;
    }
    return query_.param ? Turn::Gone : Turn::Done;
}

} // namespace cunductor::host
