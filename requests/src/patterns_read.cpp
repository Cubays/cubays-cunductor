#include "patterns_read.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>

#include "curve_values.h"

namespace cunductor::requests {
namespace {

constexpr size_t kMostStretches = 24;       // in the row of a track
constexpr int kMostEvents = 200;            // in one answer
constexpr size_t kMostSteps = 1500;         // ... then the other patterns come without their lanes
constexpr double kTicks = 480;              // of a quarter note: Cubase shows an offset in them

double percent(double v) { return std::round(v * 100); }

std::string stepText(double quarters)
{
    for (int n = 1; n <= 128; n *= 2)
        for (const auto& [part, name] : { std::pair(1.0, ""), std::pair(2.0 / 3, " triplet"), std::pair(1.5, " dotted") })
            if (std::abs(quarters - 4.0 / n * part) < 1e-6) return "1/" + std::to_string(n) + name;
    char beats[32];
    snprintf(beats, sizeof beats, "%.4g quarter notes", quarters);
    return beats;
}
const char* wayText(host::PatternWay way)
{
    return way == host::PatternWay::Backward ? "backward" : way == host::PatternWay::Alternating ? "alternating" : "forward";
}

// What a step has besides its place, in the numbers of the Pattern Editor.
struct Value {
    const char* name;
    double usual;
    double (*of)(const host::PatternStep&);
};
constexpr Value kValues[] = {
    { "velocity", -1, [](const host::PatternStep& s) { return (double)s.velocity; } },     // always told
    { "velocity_variance", 0, [](const host::PatternStep& s) { return percent(s.variance); } },
    { "probability", 100, [](const host::PatternStep& s) { return percent(s.probability); } },
    { "repeats", 1, [](const host::PatternStep& s) { return (double)s.repeats; } },
    { "gate", 100, [](const host::PatternStep& s) { return percent(s.gate); } },
    { "offset", 0, [](const host::PatternStep& s) { return std::round(s.offset * kTicks); } },
};

double mostOften(const std::vector<host::PatternStep>& steps, const Value& v)
{
    std::map<double, int> times;
    for (const host::PatternStep& s : steps) ++times[v.of(s)];
    return std::max_element(times.begin(), times.end(), [](const auto& a, const auto& b) { return a.second < b.second; })->first;
}

Json laneRead(const host::PatternLane& l, const host::Pattern& in)
{
    Json j = Json::object().set("pitch", l.pitch);
    if (!l.name.empty()) j.set("sound", l.name);
    if (l.solo) j.set("solo", true);
    if (l.muted) j.set("muted", true);
    if (l.silent && !l.muted) j.set("silent", true);
    if (l.steps != in.steps) j.set("steps", l.steps);
    if (l.fits) j.set("step", "fit");
    else if (std::abs(l.step - in.step) > 1e-9) j.set("step", stepText(l.step));
    if (l.way != in.way) j.set("direction", wayText(l.way));
    if (percent(l.swing) != percent(in.swing)) j.set("swing", percent(l.swing));
    if (const double ticks = std::round(l.offset * kTicks * 10) / 10) j.set("lane_offset", ticks);
    double lane[std::size(kValues)];
    for (size_t i = 0; i < std::size(kValues); ++i) {
        lane[i] = mostOften(l.on, kValues[i]);
        if (lane[i] != kValues[i].usual) j.set(kValues[i].name, lane[i]);
    }
    Json on = Json::array();
    for (const host::PatternStep& s : l.on) {
        Json own = Json::object();
        if (s.length > 1) own.set("tied", s.length);
        for (size_t i = 0; i < std::size(kValues); ++i)
            if (const double v = kValues[i].of(s); v != lane[i]) own.set(kValues[i].name, v);
        if (own.members().empty()) on.push(s.step + 1);
        else on.push(Json::array().push(s.step + 1).push(std::move(own)));
    }
    return j.set("on", std::move(on));
}

Json nameOf(const host::PatternLane& l) { return l.name.empty() ? Json(l.pitch) : Json(l.name); }

} // namespace

void patternsOnto(Json& row, uint64_t track)
{
    const std::vector<host::PatternEvent> events = host::patternEventsOf(track);
    if (events.empty()) return;
    host::Bars bars;
    std::vector<std::pair<int, int>> stretches;
    for (const host::PatternEvent& e : events) {
        const auto first = bars.around(e.start), last = bars.around(std::max(e.start, e.end - 2 * host::kSamePlace));
        if (!first || !last) continue;
        if (!stretches.empty() && first->number <= stretches.back().second + 1) stretches.back().second = std::max(stretches.back().second, last->number);
        else stretches.emplace_back(first->number, last->number);
    }
    row.set("pattern_events", (int64_t)events.size());
    Json out = Json::array();
    for (size_t i = 0; i < stretches.size() && i < kMostStretches; ++i) out.push(Json::array().push(stretches[i].first).push(stretches[i].second));
    if (stretches.size() > kMostStretches) out.push("more");
    row.set("pattern_bars", std::move(out));
}

Json patternRead(const host::Pattern& p)
{
    Json j = Json::object();
    if (!p.name.empty()) j.set("name", p.name);
    j.set("steps", p.steps).set("step", stepText(p.step));
    if (p.way != host::PatternWay::Forward) j.set("direction", wayText(p.way));
    if (percent(p.swing)) j.set("swing", percent(p.swing));
    Json lanes = Json::array(), empty = Json::array(), automation = Json::array(), controllers = Json::array();
    for (const host::PatternLane& l : p.lanes) {
        if (!l.on.empty()) lanes.push(laneRead(l, p));
        else if (p.drum) empty.push(nameOf(l));
    }
    j.set("lanes", std::move(lanes));
    if (!empty.items().empty()) j.set("empty_lanes", std::move(empty));
    for (const host::PatternCurve& c : p.curves) {
        Json one = Json::object();
        if (c.controller >= 0) one.set("cc", c.controller);
        one.set("name", c.name);
        if (c.lane >= 0 && c.lane < (int)p.lanes.size()) one.set("of_lane", nameOf(p.lanes[(size_t)c.lane]));
        one.set("steps_set", c.used);
        (c.controller >= 0 ? controllers : automation).push(std::move(one));
    }
    if (!automation.items().empty()) j.set("automation", std::move(automation));
    if (!controllers.items().empty()) j.set("controllers", std::move(controllers));
    return j;
}

PatternsRead::PatternsRead(uint64_t track, double from, double to, bool withSteps, host::Bars& bars) : track_(track), withSteps_(withSteps)
{
    int told = 0;
    for (const host::PatternEvent& e : host::patternEventsOf(track)) {
        if (e.end <= from + host::kSamePlace || e.start >= to - host::kSamePlace) continue;
        auto in = std::find_if(played_.begin(), played_.end(), [&](const Played& p) { return p.number == e.pattern; });
        if (in == played_.end()) in = played_.insert(in, { e.pattern });
        if (++told > kMostEvents) {
            ++moreEvents_;
            continue;
        }
        Json one = Json::object().set("start", placeOf(e.start, bars)).set("end", placeOf(e.end, bars));
        if (e.selected) one.set("selected", true);
        if (e.muted) one.set("muted", true);
        in->events.push(std::move(one));
    }
}

bool PatternsRead::next()
{
    if (at_ >= played_.size()) return false;
    Played& p = played_[at_++];
    Json j = Json::object().set("pattern", p.number + 1).set("events", std::move(p.events));
    if (withSteps_ && steps_ > kMostSteps) ++short_;
    else if (const auto pattern = withSteps_ ? host::readPattern(track_, p.number) : std::nullopt) {
        for (const host::PatternLane& l : pattern->lanes) steps_ += l.on.size();
        const Json read = patternRead(*pattern);
        for (const auto& [name, value] : read.members()) j.set(name, value);
    }
    patterns_.push(std::move(j));
    return true;
}

void PatternsRead::onto(Json& reply)
{
    if (played_.empty()) return;
    reply.set("patterns", std::move(patterns_));
    if (moreEvents_) reply.set("more_pattern_events", moreEvents_);
    if (short_) reply.set("patterns_without_lanes", short_);
}

} // namespace cunductor::requests
