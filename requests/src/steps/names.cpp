#include "names.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "cunductor/clean_text.h"
#include "cunductor/song_track.h"
#include "cunductor/texts.h"

namespace cunductor::requests {
namespace {

std::string ordinal(int n)
{
    const int tens = n / 10 % 10, ones = n % 10;
    const char* end = tens == 1 ? "th" : ones == 1 ? "st" : ones == 2 ? "nd" : ones == 3 ? "rd" : "th";
    return std::to_string(n) + end;
}

} // namespace

Words trackLabel(const std::string& name, const host::TrackNames::Spot& spot)
{
    if (name.empty()) return name;
    if (!spot.row) return say("{0} (not in the track list)", name);
    if (spot.same < 2) return name;
    const Words nth = speaksEnglish() ? Words(ordinal(spot.nth)) : Words(ordinal(spot.nth), std::to_string(spot.nth));
    return spot.number ? say("{0} ({1} of {2}, track {3})", name, nth, spot.same, spot.number) : say("{0} ({1} of {2}, row {3})", name, nth, spot.same, spot.row);
}

Words pluginLabel(const host::ParameterPlace& p)
{
    switch (p.seat) {
    case host::Seat::Insert: return say("{0} (insert {1})", p.pluginName, p.number);
    case host::Seat::Instrument: return say("{0} (instrument)", p.pluginName);
    case host::Seat::Rack: return say("{0} (rack instrument {1})", p.pluginName, p.number);
    case host::Seat::Modulator: return say("{0} (modulator {1})", p.pluginName, p.number);
    case host::Seat::Strip: return say("{0} (channel strip)", p.pluginName);
    case host::Seat::Eq: return say("EQ");
    case host::Seat::Pre: return say("Pre");
    case host::Seat::Unknown: break;
    }
    return say("{0} (its slot is not known)", p.pluginName);
}

std::string pitchName(int pitch)
{
    static const char* const kNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return kNames[pitch % 12] + std::to_string(pitch / 12 - 2);
}

Words barRange(int first, int last) { return first == last ? say("bar {0}", first) : say("bars {0} to {1}", first, last); }

Words barsOf(double start, double end, host::Bars& bars)
{
    const std::optional<host::Bar> first = bars.around(start), after = bars.around(end), last = bars.around(end - 2 * host::kSamePlace);
    if (!first || !after || !last) return say("outside the project");
    if (start - first->start < host::kSamePlace && end - after->start < host::kSamePlace) return barRange(first->number, last->number);
    const auto place = [](const host::Bar& b, double at) {
        char beat[32];
        snprintf(beat, sizeof beat, "%.4g", std::max(1.0, b.beatAt(at)));
        return say("bar {0} beat {1}", b.number, beat);
    };
    return say("{0} to {1}", place(*first, start), place(*after, end));
}

std::string readPlace(const Json& bar, const Json& beat, host::Bars& bars, double& out)
{
    const int64_t number = bar.intOr(INT64_MIN);
    const double at = beat.numberOr(0);
    const std::optional<host::Bar> b = bar.isInt() && number > -100000 && number < 100000 ? bars.number((int)number) : std::nullopt;
    if (!b) return "bar " + bar.dump() + " is not in this project";
    if (!beat.isNumber() || !std::isfinite(at) || !b->has(at)) return "bar " + bar.dump() + " has no beat " + beat.dump() + "; its first beat is 1";
    out = b->at(at);
    return {};
}

std::string readBars(const Json& from, const Json& to, host::Bars& bars, BarRange& out)
{
    const std::optional<host::Song> song = host::readSong();
    if (!song) return "the bars cannot be read here";
    const int64_t first = from.intOr(INT64_MIN), last = to.isNull() ? first : to.intOr(INT64_MIN);
    const std::string range = "the project goes from bar " + std::to_string(song->firstBar) + " to bar " + std::to_string(song->lastBar);
    if (first < song->firstBar || last > song->lastBar || first > song->lastBar) return range;
    if (last < first) return "\"to_bar\" is before \"from_bar\"";
    const std::optional<host::Bar> a = bars.number((int)first), b = bars.number((int)last);
    if (!a || !b) return range;
    out = { *a, *b, a->start, std::min(b->start + b->length, song->length) };
    return {};
}

std::string alsoHeard(const std::vector<uint64_t>& tracks)
{
    constexpr size_t kNamed = 8;
    std::string all;
    const size_t said = std::min(tracks.size(), kNamed);
    for (size_t i = 0; i < said; ++i) {
        const std::optional<host::Track> t = host::readTrack(tracks[i]);
        all += (all.empty() ? "" : ", ") + (t ? panel::cleanText(t->name, 100) : std::string("a hidden track"));
    }
    if (tracks.size() > said) all += " and " + std::to_string(tracks.size() - said) + " more";
    return all + ": Cubase plays every track whose mute automation is on along with a chosen one";
}

} // namespace cunductor::requests
