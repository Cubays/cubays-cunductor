#include "measured.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace cunductor::helper {
namespace {

constexpr double kSilentDb = -80;       // no sample above it
constexpr double kNothingDb = -90;      // a band below it tells nothing
constexpr double kEarlySeconds = 0.012; // a hit found that much before a beat is the one on it

// One decimal; none for what JSON has no number for.
Json rounded(double v) { return std::isfinite(v) ? Json(std::round(v * 10) / 10) : Json(); }

std::string nameOf(const measure::Band& b)
{
    return b.centreHz >= 1000 ? std::to_string((int)std::lround(b.centreHz / 1000)) + " kHz" : std::to_string((int)std::lround(b.centreHz)) + " Hz";
}

Json stereoOf(const measure::Stereo& s)
{
    Json out = Json::object();
    if (std::isinf(s.sidesDb) && s.sidesDb < 0) return out.set("mono", true);
    out.set("sides_db", rounded(s.sidesDb)).set("correlation", std::round(s.correlation * 100) / 100).set("balance_db", rounded(s.balanceDb));
    return out;
}

// [bar, beat] of a place in the file, by the bars around it.
Json placeOf(double seconds, const std::vector<Json>& bars)
{
    size_t n = 0;
    while (n + 2 < bars.size() && seconds + kEarlySeconds >= bars[n + 1].items()[1].numberOr(0)) ++n;
    const double from = bars[n].items()[1].numberOr(0), to = bars[n + 1].items()[1].numberOr(0), beats = bars[n].items()[2].numberOr(4);
    const double beat = to > from ? 1 + std::max(0.0, seconds - from) / (to - from) * beats : 1;
    return Json::array().push(bars[n].items()[0]).push(std::round(beat * 100) / 100);
}

} // namespace

measure::View viewOf(const Sound& s) { return { s.samples.data(), s.frames(), s.channels, (double)s.sampleRate }; }

Json measured(const Sound& s, const Json& bars, size_t mostHits)
{
    const measure::View v = viewOf(s);
    const measure::Levels level = measure::levels(v);
    Json out = Json::object();
    if (level.peakDb <= kSilentDb) return out.set("silent", true);
    out.set("loudness_lufs", rounded(measure::loudness(v).lufs)).set("peak_db", rounded(level.peakDb)).set("rms_db", rounded(level.rmsDb));
    Json tone = Json::object();
    for (const measure::Band& b : measure::octaveBands(v)) tone.set(nameOf(b), b.db > kNothingDb ? rounded(b.db) : Json());
    out.set("tone_db", std::move(tone)).set("stereo", stereoOf(measure::stereo(v)));
    if (bars.items().size() < 2) return out;
    const measure::Onsets hits = measure::onsets(v);
    Json places = Json::array();
    for (size_t i = 0; i < std::min(hits.seconds.size(), mostHits); ++i) places.push(placeOf(hits.seconds[i], bars.items()));
    out.set("hits", std::move(places)).set("hits_total", (int64_t)hits.seconds.size());
    if (hits.startsWithSound) out.set("sounds_from_the_start", true);
    return out;
}

void addSound(Sound& to, const Sound& more)
{
    if (to.samples.empty()) {
        to = more;
        return;
    }
    if (to.channels < more.channels || to.frames() < more.frames()) {
        Sound wider{ std::vector<float>((size_t)(std::max(to.frames(), more.frames()) * std::max(to.channels, more.channels))), to.sampleRate, std::max(to.channels, more.channels) };
        for (int64_t i = 0; i < to.frames(); ++i)
            for (int c = 0; c < wider.channels; ++c) wider.samples[(size_t)(i * wider.channels + c)] = to.channels == 1 ? to.samples[(size_t)i] : c < to.channels ? to.samples[(size_t)(i * to.channels + c)] : 0;
        to = std::move(wider);
    }
    for (int64_t i = 0; i < more.frames(); ++i)
        for (int c = 0; c < to.channels; ++c)
            if (more.channels == 1 || c < more.channels) to.samples[(size_t)(i * to.channels + c)] += more.samples[(size_t)(i * more.channels + (more.channels == 1 ? 0 : c))];
}

Json difference(const Sound& earlier, const Sound& now, const measure::Matched& matched)
{
    Json out = Json::object();
    if (!matched.reason.empty()) return out.set("not_compared", matched.reason);
    const measure::View a = viewOf(earlier), b = viewOf(now);
    const double louder = matched.differenceLu;
    out.set("louder_by_lu", rounded(louder)).set("peak_db", rounded(measure::levels(b).peakDb - measure::levels(a).peakDb));
    const std::vector<measure::Band> was = measure::octaveBands(a), is = measure::octaveBands(b);
    Json tone = Json::object();
    for (size_t i = 0; i < std::min(was.size(), is.size()); ++i)
        tone.set(nameOf(is[i]), was[i].db > kNothingDb && is[i].db > kNothingDb ? rounded(is[i].db - was[i].db - louder) : Json());
    return out.set("tone_db_when_equally_loud", std::move(tone));
}

} // namespace cunductor::helper
