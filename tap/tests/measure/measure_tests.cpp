#include <random>
#include "check.h"
#include "cunductor/measure.h"

using namespace cunductor::measure;

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Sound {
    std::vector<float> samples;
    int channels;
    double rate;
    View view() const { return { samples.data(), int64_t(samples.size()) / channels, channels, rate }; }
};

Sound sine(double hz, double peakDb, double seconds, int channels, double rate, int onlyChannel = -1)
{
    Sound s{ {}, channels, rate };
    const double a = std::pow(10.0, peakDb / 20.0);
    for (int64_t i = 0; i < int64_t(seconds * rate); ++i)
        for (int c = 0; c < channels; ++c)
            s.samples.push_back(onlyChannel < 0 || onlyChannel == c ? float(a * std::sin(2 * kPi * hz * double(i) / rate)) : 0.f);
    return s;
}

Sound append(Sound a, const Sound& b)
{
    a.samples.insert(a.samples.end(), b.samples.begin(), b.samples.end());
    return a;
}

}  // namespace

CASE(levels_sine)
{
    const Sound s = sine(1000, -6, 1, 2, 48000, 0);
    const Levels l = levels(s.view());
    CHECK_NEAR(l.peakDb, -6.0, 0.001);
    CHECK_NEAR(l.channelRmsDb[0], -9.0103, 0.001);
    CHECK_NEAR(l.rmsDb, -12.0206, 0.001);           // one of two channels
    CHECK(std::isinf(l.channelPeakDb[1]) && l.channelPeakDb[1] < 0);
}

// Known values of BS.1770: 997 Hz at 0 dBFS in one channel is -3.01 LUFS. EBU Tech 3341 cases 1, 2 and 3 for the rest.
CASE(loudness_reference)
{
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 }) {
        CHECK_NEAR(loudness(sine(997, 0, 3, 2, rate, 0).view()).lufs, -3.01, rate == 48000 ? 0.01 : 0.05);
        CHECK_NEAR(loudness(sine(997, 0, 3, 1, rate).view()).lufs, -3.01, rate == 48000 ? 0.01 : 0.05);
        CHECK_NEAR(loudness(sine(1000, -23, 20, 2, rate).view()).lufs, -23.0, 0.1);
        CHECK_NEAR(loudness(sine(1000, -33, 20, 2, rate).view()).lufs, -33.0, 0.1);
    }
    const Sound gate = append(append(sine(1000, -36, 10, 2, 48000), sine(1000, -23, 60, 2, 48000)), sine(1000, -36, 10, 2, 48000));
    const Loudness l = loudness(gate.view());
    CHECK_NEAR(l.lufs, -23.0, 0.1);
    CHECK(l.gated);
}

CASE(loudness_weighting)
{
    // The shelf lifts the top by 4 dB (0.691 dB of it are already in the reference at 1 kHz), the high-pass cuts the bottom.
    CHECK_NEAR(loudness(sine(10000, -20, 3, 2, 48000).view()).lufs, -20 + 4.0 - 0.69, 0.1);
    CHECK(loudness(sine(25, -20, 3, 2, 48000).view()).lufs < -28);
}

CASE(loudness_short_and_silent)
{
    const Loudness s = loudness(sine(1000, -20, 0.2, 2, 48000).view());
    CHECK(!s.gated);
    CHECK_NEAR(s.lufs, -20, 0.2);
    CHECK(std::isinf(loudness(Sound{ std::vector<float>(96000, 0.f), 2, 48000 }.view()).lufs));
}

CASE(loudness_silence_after)
{
    const Sound tone = sine(1000, -23, 10, 2, 48000);
    const Loudness l = loudness(append(tone, Sound{ std::vector<float>(2 * 48000 * 60, 0.f), 2, 48000 }).view());
    CHECK(l.gated);
    CHECK_NEAR(l.lufs, loudness(tone.view()).lufs, 0.1);
}

CASE(bands_sine)
{
    for (double rate : { 44100.0, 48000.0, 96000.0 }) {
        const Sound s = sine(1000, -6, 2, 2, rate);
        for (const Band& b : octaveBands(s.view())) {
            if (b.centreHz == 1000)
                CHECK_NEAR(b.db, -9.01, 0.05);
            else
                CHECK(b.db < -60, "%.0f Hz: %.1f dB", b.centreHz, b.db);
        }
    }
}

CASE(bands_white_noise)
{
    std::mt19937 rng(1);
    std::normal_distribution<float> d(0.f, 0.1f);
    Sound s{ {}, 1, 48000 };
    for (int i = 0; i < 48000 * 20; ++i)
        s.samples.push_back(d(rng));
    const auto b = octaveBands(s.view());
    // Flat density: an octave holds width / 24 kHz of the power, 3 dB more in each next one.
    for (size_t i = 2; i < b.size(); ++i)
        CHECK_NEAR(b[i].db, -20 + 10 * std::log10(b[i].centreHz * (std::sqrt(2.0) - 1 / std::sqrt(2.0)) / 24000), 0.6);
}

CASE(match_sines)
{
    const Sound a = sine(1000, -12, 3, 2, 48000), b = sine(1000, -18.5, 3, 2, 48000);
    const std::vector<float> beforeA = a.samples, beforeB = b.samples;
    for (int swap = 0; swap < 2; ++swap) {
        const Matched m = swap ? matchLoudness(b.view(), a.view()) : matchLoudness(a.view(), b.view());
        CHECK_NEAR(m.differenceLu, swap ? 6.5 : -6.5, 0.01);
        CHECK_NEAR(m.residualLu, 0, 0.001);
        CHECK_NEAR(swap ? m.gainDbB : m.gainDbA, -6.5, 0.01);
        CHECK((swap ? m.gainDbA : m.gainDbB) == 0);
        CHECK((swap ? m.a : m.b) == b.samples);     // the quieter one is an exact copy
    }
    CHECK(a.samples == beforeA && b.samples == beforeB);
}

CASE(match_level_only_difference)
{
    // The same noise 3 dB down must come back as the same sound.
    std::mt19937 rng(2);
    std::normal_distribution<float> d(0.f, 0.1f);
    Sound a{ {}, 2, 48000 }, b = a;
    for (int i = 0; i < 2 * 48000 * 4; ++i) {
        a.samples.push_back(d(rng));
        b.samples.push_back(a.samples.back() * float(std::pow(10.0, -3.0 / 20)));
    }
    const Matched m = matchLoudness(a.view(), b.view());
    CHECK_NEAR(m.differenceLu, -3.0, 0.001);
    double worst = 0;
    for (size_t i = 0; i < m.a.size(); ++i)
        worst = std::max(worst, double(std::abs(m.a[i] - m.b[i])));
    CHECK(worst < 1e-5, "worst %.2e", worst);
}

CASE(match_silent)
{
    const Sound a = sine(1000, -12, 1, 2, 48000), quiet{ std::vector<float>(96000, 0.f), 2, 48000 };
    CHECK(!matchLoudness(a.view(), quiet.view()).reason.empty());
    CHECK(matchLoudness(quiet.view(), a.view()).a.empty());
}

CASE(stereo_places)
{
    const Stereo same = stereo(sine(440, -6, 1, 2, 48000).view()), mono = stereo(sine(440, -6, 1, 1, 48000).view());
    CHECK_NEAR(same.correlation, 1, 1e-9);
    CHECK(std::isinf(same.sidesDb) && same.balanceDb == 0 && std::isinf(mono.sidesDb) && mono.correlation == 1);
    Sound against = sine(440, -6, 1, 2, 48000);
    for (size_t i = 1; i < against.samples.size(); i += 2)
        against.samples[i] = -against.samples[i];
    CHECK_NEAR(stereo(against.view()).correlation, -1, 1e-9);
    CHECK(stereo(against.view()).sidesDb > 200, "%f", stereo(against.view()).sidesDb);
    Sound two = sine(440, -6, 1, 2, 48000);             // another tone to the right, 6 dB softer: nothing in common
    for (size_t i = 1; i < two.samples.size(); i += 2)
        two.samples[i] = float(0.25 * std::sin(2 * kPi * 1000 * double(i / 2) / 48000));
    const Stereo wide = stereo(two.view());
    CHECK_NEAR(wide.correlation, 0, 0.001);
    CHECK_NEAR(wide.sidesDb, 0, 0.01);
    CHECK_NEAR(wide.balanceDb, 20 * std::log10(0.25) + 6, 0.01);
    CHECK(stereo(sine(440, -6, 1, 2, 48000, 0).view()).balanceDb < -200);
}

CASE(onsets_known_times)
{
    for (double rate : { 44100.0, 48000.0, 96000.0 }) {
        const std::vector<double> times = { 0.25, 0.5, 0.75, 1.1, 1.2, 2.0 };
        Sound s{ std::vector<float>(size_t(2.5 * rate) * 2, 0.f), 2, rate };
        std::mt19937 rng(3);
        std::normal_distribution<float> d(0.f, 0.0005f);
        for (float& x : s.samples)
            x = d(rng);
        for (size_t n = 0; n < times.size(); ++n)       // decaying tones, low and high, loud and soft
            for (int64_t i = 0; i < int64_t(rate * 0.3); ++i) {
                const int64_t at = int64_t(times[n] * rate) + i;
                const double t = double(i) / rate, x = (n % 2 ? 0.05 : 0.5) * std::exp(-t * 25) * std::sin(2 * kPi * (n % 3 ? 220 : 2000) * t);
                s.samples[size_t(at * 2)] += float(x);
                s.samples[size_t(at * 2 + 1)] += float(x);
            }
        const Onsets o = onsets(s.view());
        CHECK(o.seconds.size() == times.size(), "%zu found at %.0f", o.seconds.size(), rate);
        for (size_t n = 0; n < std::min(times.size(), o.seconds.size()); ++n)
            CHECK_NEAR(o.seconds[n], times[n], 0.005);
    }
}

CASE(onsets_none)
{
    const Onsets steady = onsets(sine(440, -12, 2, 1, 48000).view());
    CHECK(steady.seconds.empty(), "%zu found", steady.seconds.size());
    CHECK(steady.startsWithSound);
    const Onsets silent = onsets(Sound{ std::vector<float>(48000, 0.f), 1, 48000 }.view());
    CHECK(silent.seconds.empty() && !silent.startsWithSound);
}

int main(int argc, char** argv) { return runCases(argc > 1 ? argv[1] : nullptr); }
