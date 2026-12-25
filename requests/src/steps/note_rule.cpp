#include "note_rule.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <random>

#include "cunductor/counted.h"
#include "cunductor/texts.h"
#include "names.h"
#include "outside.h"

namespace cunductor::requests {
namespace {

constexpr double kTick = 1.0 / 480;
constexpr double kNear = 2e-3;          // a beat from cunductor_notes is rounded

// "1/16", "1/8T" for triplets, "1/4D" for dotted notes; in quarter notes. 0 = none of them.
double gridOf(const std::string& name)
{
    if (!name.starts_with("1/")) return 0;
    char* end = nullptr;
    const long part = std::strtol(name.c_str() + 2, &end, 10);
    if (part < 1 || part > 128 || (part & (part - 1))) return 0;
    const std::string kind = end;
    return kind.empty() ? 4.0 / part : kind == "T" ? 4.0 / part * 2 / 3 : kind == "D" ? 4.0 / part * 1.5 : 0;
}

std::string number(double v)
{
    char buf[32];
    snprintf(buf, sizeof buf, "%.3f", v);
    std::string s = buf;
    while (s.back() == '0') s.pop_back();
    if (s.back() == '.') s.pop_back();
    return s;
}

template <class Get> Words range(const std::vector<host::Note>& notes, Get&& get, std::string (*word)(double))
{
    double low = get(notes[0]), high = low;
    for (const host::Note& n : notes) low = std::min<double>(low, get(n)), high = std::max<double>(high, get(n));
    return word(low) == word(high) ? Words(word(low)) : say("{0} to {1}", word(low), word(high));
}

} // namespace

bool NoteWhich::takes(const host::Note& n, double partStart, double partEnd) const
{
    if (ones.empty() && !inPart(n, partStart, partEnd)) return false;
    if (n.start < from - host::kSamePlace || n.start >= to - host::kSamePlace || n.pitch < lowest || n.pitch > highest) return false;
    if ((channel >= 0 && n.channel != channel) || (selected && !n.selected)) return false;
    return ones.empty() || std::any_of(ones.begin(), ones.end(), [&](const One& o) { return o.pitch == n.pitch && std::fabs(o.start - n.start) < kNear; });
}

std::vector<host::Note> NoteWhich::of(const std::vector<host::Note>& all, double partStart, double partEnd) const
{
    std::vector<host::Note> out;
    std::copy_if(all.begin(), all.end(), std::back_inserter(out), [&](const host::Note& n) { return takes(n, partStart, partEnd); });
    return out;
}

std::string readWhich(const Json& args, const std::vector<host::Note>& all, host::Bars& bars, NoteWhich& out)
{
    if (!args["from_bar"].isNull())
        if (const std::string why = readPlace(args["from_bar"], 1, bars, out.from); !why.empty()) return "\"from_bar\": " + why;
    if (!args["to_bar"].isNull()) {
        if (const std::string why = readPlace(args["to_bar"], 1, bars, out.to); !why.empty()) return "\"to_bar\": " + why;
        const host::Bar last = *bars.number((int)args["to_bar"].intOr(1));
        out.to = last.start + last.length;
    }
    out.lowest = (int)std::clamp<int64_t>(args["lowest"].intOr(0), 0, 127);
    out.highest = (int)std::clamp<int64_t>(args["highest"].intOr(127), 0, 127);
    if (!args["channel"].isNull()) {
        const int64_t c = args["channel"].intOr(0);
        if (c < 1 || c > 16) return "\"channel\" goes from 1 to 16";
        out.channel = (int)c - 1;
    }
    out.selected = args["selected"].boolOr(false);
    const Json& list = args["notes"];
    for (size_t i = 0; i < list.items().size(); ++i) {
        const std::vector<Json>& v = list.items()[i].items();
        NoteWhich::One one{};
        const std::string word = "Note " + std::to_string(i + 1);
        if (v.size() < 3 || !v[0].isInt()) return word + " is not [pitch, bar, beat]";
        one.pitch = (int)std::clamp<int64_t>(v[0].intOr(-1), -1, 128);
        if (const std::string why = readPlace(v[1], v[2], bars, one.start); !why.empty()) return word + ": " + why;
        if (std::none_of(all.begin(), all.end(), [&](const host::Note& n) { return n.pitch == one.pitch && std::fabs(n.start - one.start) < kNear; }))
            return word + ' ' + list.items()[i].dump() + " is not in the part";
        out.ones.push_back(one);
    }
    return {};
}

std::string readRule(const Json& args, host::Bars& bars, NoteRule& out)
{
    const auto whole = [&](const char* name, int low, int high, std::optional<int>& to) -> std::string {
        if (args[name].isNull()) return {};
        const int64_t v = args[name].intOr(INT64_MIN);
        if (v < low || v > high) return '"' + std::string(name) + "\" goes from " + std::to_string(low) + " to " + std::to_string(high);
        to = (int)v;
        return {};
    };
    std::optional<int> transpose, louder, random;
    for (const std::string& why : { whole("pitch", 0, 127, out.pitch), whole("transpose", -127, 127, transpose), whole("velocity", 1, 127, out.velocity),
                                    whole("velocity_by", -126, 126, louder), whole("to_channel", 1, 16, out.channel), whole("random_velocity", 0, 64, random) })
        if (!why.empty()) return why;
    out.transpose = transpose.value_or(0);
    out.louder = louder.value_or(0);
    out.randomVelocity = random.value_or(0);
    if (out.channel) --*out.channel;
    if (out.pitch && transpose) return "give \"pitch\" or \"transpose\", not both";
    if (out.velocity && louder) return "give \"velocity\" or \"velocity_by\", not both";
    if (const Json& at = args["start"]; !at.isNull()) {
        if (at.items().size() != 2) return "\"start\" is [bar, beat]";
        double place = 0;
        if (const std::string why = readPlace(at.items()[0], at.items()[1], bars, place); !why.empty()) return "\"start\": " + why;
        out.start = place;
    }
    if (!args["length"].isNull()) {
        out.length = args["length"].numberOr(0);
        if (!(*out.length > 0 && *out.length < 10000)) return "\"length\" is in beats and above 0";
    }
    out.later = args["later"].numberOr(0);
    out.randomStart = args["random_start"].numberOr(0);
    if (!(std::fabs(out.later) < 100000) || !(out.randomStart >= 0 && out.randomStart <= 1)) return "\"later\" is in beats, \"random_start\" goes from 0 to 1 beat";
    if (out.start && out.later != 0) return "give \"start\" or \"later\", not both";
    if (!args["grid"].isNull()) {
        out.gridName = args["grid"].str();
        out.grid = gridOf(out.gridName);
        if (out.grid <= 0) return "\"grid\" is a note value such as \"1/16\", \"1/8T\" for triplets or \"1/8D\" for dotted notes";
    }
    return out.fields() ? "" : "it says nothing to change";
}

unsigned NoteRule::fields() const
{
    return (pitch || transpose ? host::kPitch : 0u) | (velocity || louder || randomVelocity ? host::kVelocity : 0u) | (channel ? host::kChannel : 0u) |
           (start || later != 0 || grid > 0 || randomStart > 0 ? host::kStart : 0u) | (length ? host::kLength : 0u);
}

Words NoteRule::apply(std::vector<host::Note>& notes, double partStart, double partEnd, double projectEnd, host::Bars& bars) const
{
    std::mt19937 dice(4711);            // its numbers are the same on every computer, those of the distributions are not
    const auto random = [&](double most) { return ((double)dice() / 0xFFFFFFFFu * 2 - 1) * most; };
    for (host::Note& n : notes) {
        const std::optional<host::Bar> bar = bars.around(n.start);
        if (!bar) return say("a note starts outside the project");
        const double beat = 4.0 / bar->unit;
        n.pitch = pitch.value_or(n.pitch + transpose);
        if (n.pitch < 0 || n.pitch > 127) return say("a note would lie outside the MIDI range, 0 to 127");
        if (fields() & host::kVelocity) n.velocity = std::clamp((int)std::lround(velocity.value_or(n.velocity + louder) + random(randomVelocity)), 1, 127);
        n.channel = channel.value_or(n.channel);
        if (length) n.length = std::max(*length * beat, kTick);
        if (fields() & host::kStart) {
            n.start = start.value_or(n.start) + later * beat;
            if (grid > 0) {
                const std::optional<host::Bar> in = bars.around(n.start);
                if (!in) return say("a note would start outside the project");
                n.start = in->start + std::round((n.start - in->start) / grid) * grid;
            }
            // Chance stays inside the project, and takes no note out of its part, where it would not be heard; the rest goes
            // where it was asked.
            if (randomStart > 0) {
                const bool in = inPart(n, partStart, partEnd);
                const double low = in ? std::max(partStart, 0.0) : 0.0;
                const double high = std::min(projectEnd - n.length, in ? partEnd - kTick : projectEnd);
                n.start = std::clamp(n.start + random(randomStart * beat), low, std::max(low, high));
            }
            if (n.start < -host::kSamePlace) return say("a note would start before the project does");
            n.start = std::max(n.start, 0.0);
        }
        if ((fields() & (host::kStart | host::kLength)) && n.start + n.length > projectEnd + host::kSamePlace) return say("a note would end after the project does");
    }
    return {};
}

Words wordsFor(const std::vector<host::Note>& notes, unsigned fields, host::Bars& bars)
{
    if (notes.empty()) return {};
    Words s;
    const auto add = [&](const Words& more) { s = s.empty() ? more : say(texts::kPair, s, more); };
    if (fields & host::kPitch) add(range(notes, [](const host::Note& n) { return n.pitch; }, [](double v) { return pitchName((int)v); }));
    if (fields & host::kStart) {
        const auto first = std::min_element(notes.begin(), notes.end(), [](const host::Note& a, const host::Note& b) { return a.start < b.start; });
        if (const std::optional<host::Bar> b = bars.around(first->start)) {
            const Words place = say("bar {0} beat {1}", b->number, number(std::max(1.0, b->beatAt(first->start))));
            add(notes.size() > 1 ? say("from {0}", place) : place);
        }
    }
    if (fields & host::kLength) {
        std::vector<host::Note> beats = notes;
        for (host::Note& n : beats)
            if (const std::optional<host::Bar> b = bars.around(n.start)) n.length *= b->unit / 4.0;
        add(say("{0} beats long", range(beats, [](const host::Note& n) { return n.length; }, number)));
    }
    if (fields & host::kVelocity) add(say("velocity {0}", range(notes, [](const host::Note& n) { return n.velocity; }, number)));
    if (fields & host::kChannel) add(say("channel {0}", range(notes, [](const host::Note& n) { return n.channel + 1; }, number)));
    return s;
}

std::string notesRecord(const std::vector<host::Note>& notes, host::Bars& bars)
{
    const auto rounded = [](double v) { return std::round(v * 1e4) / 1e4; };
    Json list = Json::array();
    for (const host::Note& n : notes)
        if (const std::optional<host::Bar> b = bars.around(n.start))
            list.push(Json::array().push(n.pitch).push(b->number).push(rounded(std::max(1.0, b->beatAt(n.start)))).push(rounded(n.length * b->unit / 4)).push(n.velocity));
    Json j = Json::object().set("notes", std::move(list));
    if (!notes.empty() && notes[0].channel && std::all_of(notes.begin(), notes.end(), [&](const host::Note& n) { return n.channel == notes[0].channel; }))
        j.set("channel", notes[0].channel + 1);
    return j.dump();
}

} // namespace cunductor::requests
