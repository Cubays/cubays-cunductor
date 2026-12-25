// Whether a sound lies on its written notes or octaves away: sounds made here, each playing a melody whose notes are known.
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

#include "cunductor/measure.h"

using namespace cunductor::measure;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kRate = 48000;

using Voice = std::function<double(double hz, double t)>;

double sine(double hz, double t) { return std::sin(2 * kPi * hz * t); }
// Partials 1, 2, 3 .. with these weights.
Voice partials(std::function<double(int)> weight)
{
    return [weight](double hz, double t) {
        double s = 0;
        for (int n = 1; n <= 24 && n * hz < 15000; ++n) s += weight(n) * std::sin(2 * kPi * n * hz * t + n);
        return s;
    };
}
const Voice saw = partials([](int n) { return 1.0 / n; });
const Voice square = partials([](int n) { return n % 2 ? 1.0 / n : 0.0; });
const Voice weakFundamental = partials([](int n) { return n == 1 ? 0.03 : 1.0 / n; });
const Voice noFundamental = partials([](int n) { return n == 1 ? 0.0 : 1.0 / n; });
double detuned(double hz, double t)
{
    double s = 0;
    for (const double cent : { -14, -6, 0, 7, 15 }) s += saw(hz * std::exp2(cent / 1200), t + cent / 9);
    return s;
}
double bell(double hz, double t) { return sine(hz, t) * std::exp(-3 * t) + 0.3 * sine(hz * 2.76, t) * std::exp(-9 * t); }
double noise(double, double)
{
    static unsigned seed = 1;
    seed = seed * 1664525 + 1013904223;
    return seed / 2147483648.0 - 1;
}

struct Played {
    std::vector<float> samples;
    std::vector<WrittenNote> notes;
    std::optional<int> octaves() const { return octavesFromNotes({ samples.data(), (int64_t)samples.size(), 1, kRate }, notes); }
};
// Eighth notes, each sounding on into the next one; `step` 0: all at once. The sound plays `off` semitones away from what is written.
Played play(const Voice& voice, const std::vector<int>& melody, double off = 0, double step = 0.25, double length = 0.2)
{
    Played p;
    p.samples.resize((size_t)((melody.size() * step + length + 0.3) * kRate));
    for (size_t i = 0; i < melody.size(); ++i) {
        const double start = 0.05 + i * step, hz = 440 * std::exp2((melody[i] + off - 69) / 12);
        const size_t first = (size_t)(start * kRate);
        for (size_t k = 0; k < (size_t)((length + 0.1) * kRate) && first + k < p.samples.size(); ++k) {
            const double t = (double)k / kRate;
            p.samples[first + k] += (float)(0.1 * voice(hz, t) * std::min(1.0, t / 0.005) * (t < length ? 1 : 1 - (t - length) / 0.1));
        }
        p.notes.push_back({ start, start + length, melody[i] });
    }
    return p;
}
Played joined(Played a, const Played& b)
{
    const double at = (double)a.samples.size() / kRate;
    a.samples.insert(a.samples.end(), b.samples.begin(), b.samples.end());
    for (WrittenNote n : b.notes) a.notes.push_back({ n.start + at, n.end + at, n.pitch });
    return a;
}

} // namespace

void octaves(int& checks, int& failures)
{
    const auto check = [&](const char* what, double off, std::optional<int> is, std::optional<int> wanted) {
        ++checks;
        if (is == wanted) return;
        ++failures;
        printf("FAILED octaves: %s, %+.0f semitones: %s\n", what, off, is ? std::to_string(*is).c_str() : "not said");
    };
    const std::vector<int> lead = { 62, 64, 66, 64, 62, 59, 62, 66, 64, 69 }, bass = { 38, 38, 45, 40, 42, 38, 43, 45 };
    const struct { const char* name; Voice voice; } sure[] = { { "sine", sine }, { "saw", saw }, { "square", square }, { "detuned saw", detuned }, { "weak fundamental", weakFundamental },
                                                               { "no fundamental", noFundamental }, { "bell", bell } };
    for (const auto& s : sure) {
        for (const int octave : { -1, 0, 1, 2 }) check(s.name, 12 * octave, play(s.voice, lead, 12 * octave).octaves(), octave);
        for (const int octave : { 0, 1 }) check(s.name, 12 * octave, play(s.voice, bass, 12 * octave).octaves(), octave);
        check(s.name, 7, play(s.voice, lead, 7).octaves(), std::nullopt);       // only octaves are said
    }
    check("bass an octave lower", -12, play(saw, { 45, 45, 52, 47, 49, 45, 50, 52 }, -12).octaves(), -1);

    const auto mixed = [](double other, double level) { return Voice([=](double hz, double t) { return saw(hz, t) + level * saw(hz * other, t); }); };
    const Voice sub = [](double hz, double t) { return saw(hz, t) + 0.7 * sine(hz / 2, t); };
    const struct { const char* name; Voice voice; } unsure[] = { { "with a fifth", mixed(1.5, 1) }, { "with a sub", sub }, { "mostly an octave higher", mixed(2, 9) }, { "noise", noise } };
    for (const auto& s : unsure)
        for (const int octave : { -1, 0, 1 }) check(s.name, 12 * octave, play(s.voice, lead, 12 * octave).octaves(), std::nullopt);

    // Not enough to go by.
    check("three notes", 12, play(saw, { 60, 64, 67 }, 12).octaves(), std::nullopt);
    check("one pitch", 0, play(saw, { 60, 60, 60, 60, 60, 60 }).octaves(), std::nullopt);
    check("a chord", 12, play(saw, { 60, 64, 67, 71, 74 }, 12, 0, 1).octaves(), std::nullopt);
    check("nothing played", 0, Played{ std::vector<float>(kRate), { { 0, 0.2, 60 }, { 0.2, 0.4, 62 }, { 0.4, 0.6, 64 }, { 0.6, 0.8, 65 } } }.octaves(), std::nullopt);
    // Every key its own sound, most notes on one of them.
    const Voice hat = [](double, double t) { return noise(0, 0) * std::exp(-40 * t); }, tom = [](double, double t) { return sine(110, t); }, kick = [](double, double t) { return sine(55, t); };
    check("drums", 0, joined(joined(play(hat, { 42, 42, 42, 42, 42, 42 }), play(tom, { 45, 45 })), play(kick, { 36, 36, 36 })).octaves(), std::nullopt);
    // Slurred: each note begins a little before the one before it ends.
    check("legato", 12, play(saw, lead, 12, 0.25, 0.265).octaves(), 1);
}
