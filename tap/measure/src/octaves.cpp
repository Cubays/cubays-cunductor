#include "cunductor/measure.h"
#include <algorithm>
#include <cmath>
#include <map>
#include "fft.h"

namespace cunductor::measure {
namespace {

// The spectra of the notes are laid over each other by their written pitch: what belongs to the sound falls on one place then, and the
// tail of the note before or a chord of another track does not. The place of its lowest partial is the answer, if all the others fit it.

constexpr int    kFrom = -36, kTo = 60;         // semitones around the written note
constexpr int    kCells = 4;                    // in a semitone
constexpr int    kRow = (kTo - kFrom) * kCells + 1;
constexpr double kNothing = -200;               // dB
constexpr double kLowestHz = 25;
constexpr size_t kMostNotes = 32;
constexpr size_t kFewestNotes = 4, kFewestPitches = 3;
constexpr double kMostOfThem = 0.75;            // of the pitches

using Row = std::vector<double>;                // dB below the loudest place of the note

double semitones(double ratio) { return 12 * std::log2(ratio); }
double placeOf(int cell) { return kFrom + double(cell) / kCells; }
double median(std::vector<double> v)
{
    std::sort(v.begin(), v.end());
    return v.empty() ? 0 : (v[(v.size() - 1) / 2] + v[v.size() / 2]) / 2;
}

struct Heard {                                  // one note
    int pitch = 0;
    double hz = 0, seconds = 0, bin = 0;        // as written; how much of it was looked at; Hz of a step in `level`
    std::vector<double> level;

    double loudest(double from, double to) const
    {
        const size_t a = size_t(std::max(0.0, from / bin)), b = std::min(size_t(std::ceil(to / bin)), level.size() - 1);
        return a > b ? 0 : *std::max_element(level.begin() + a, level.begin() + b + 1);
    }
    Row row() const
    {
        Row r(kRow, 0);
        for (int i = 0; i < kRow; ++i)
            if (const double at = hz * std::exp2(placeOf(i) / 12); at > kLowestHz) r[i] = loudest(at * std::exp2(-0.5 / kCells / 12), at * std::exp2(0.5 / kCells / 12));
        const double top = *std::max_element(r.begin(), r.end());
        for (double& x : r) x = x > 0 ? std::max(kNothing, 20 * std::log10(x / top)) : kNothing;
        return r;
    }
    // Where its partial near that place really is.
    std::optional<double> exactly(double place) const
    {
        const double at = hz * std::exp2(place / 12), half = std::max(at * 0.06, std::min(1.5 / seconds, at / 4));
        const size_t a = size_t((at - half) / bin), b = size_t((at + half) / bin) + 1;
        if (a < 1 || b + 1 >= level.size()) return std::nullopt;
        const size_t i = size_t(std::max_element(level.begin() + a, level.begin() + b + 1) - level.begin());
        if (i == a || i == b) return std::nullopt;
        const double l = std::log(level[i - 1] + 1e-12), m = std::log(level[i] + 1e-12), r = std::log(level[i + 1] + 1e-12), bend = l - 2 * m + r;
        const double found = semitones((double(i) + (bend != 0 ? (l - r) / (2 * bend) : 0)) * bin / hz);
        return std::fabs(found - place) < 1.5 ? std::optional<double>(found) : std::nullopt;
    }
};

// The parts of the notes in which no other one sounds.
std::vector<WrittenNote> alone(const std::vector<WrittenNote>& notes)
{
    constexpr double kTogether = 0.02, kOverlap = 0.03, kShortest = 0.09;
    std::vector<WrittenNote> out;
    for (size_t i = 0; i < notes.size(); ++i) {
        WrittenNote n = notes[i];
        for (size_t j = 0; j < notes.size(); ++j) {
            const WrittenNote& other = notes[j];
            if (j == i || other.start >= n.end || other.end <= notes[i].start + kOverlap) continue;
            n.end = other.start <= n.start + kTogether ? n.start : other.start;
        }
        if (n.end - n.start >= kShortest) out.push_back(n);
    }
    if (out.size() <= kMostNotes) return out;
    std::vector<WrittenNote> some;
    for (size_t i = 0; i < kMostNotes; ++i) some.push_back(out[i * out.size() / kMostNotes]);
    return some;
}

std::optional<Heard> hear(const View& v, const WrittenNote& n)
{
    constexpr double kMost = 0.3, kAudible = 3e-4;
    const double length = n.end - n.start, from = n.start + std::min(0.03, length / 5);         // without the attack
    const int64_t first = int64_t(from * v.sampleRate), count = std::min(int64_t(std::min(n.end, from + kMost) * v.sampleRate), v.frames) - first;
    Heard h{ n.pitch, 440 * std::exp2((n.pitch - 69) / 12.0), double(count) / v.sampleRate, 0, {} };
    if (first < 0 || h.seconds < 0.06 || h.seconds * h.hz < 6) return std::nullopt;
    // A real signal in a transform of half the size: even samples in the one part, odd ones in the other.
    size_t half = 1;
    while (half < size_t(count)) half *= 2;
    const std::vector<double> w = hann(size_t(count));
    std::vector<std::complex<double>> x(half);
    for (int64_t i = 0; i < count; ++i) {
        double s = 0;
        for (int c = 0; c < v.channels; ++c) s += v.samples[(first + i) * v.channels + c];
        s *= w[size_t(i)] / v.channels;
        x[size_t(i / 2)] += i % 2 ? std::complex<double>(0, s) : std::complex<double>(s, 0);
    }
    fft(x);
    h.bin = v.sampleRate / double(2 * half);
    h.level.resize(half);
    const std::complex<double> turn = std::polar(1.0, -3.14159265358979323846 / double(half));
    std::complex<double> t = 1;
    for (size_t k = 0; k < half; ++k, t *= turn) {
        const std::complex<double> a = x[k], b = std::conj(x[(half - k) % half]);
        h.level[k] = std::abs((a + b) * 0.5 + t * (a - b) * std::complex<double>(0, -0.5)) * 4 / double(count);
    }
    return h.loudest(kLowestHz, v.sampleRate / 2) < kAudible ? std::nullopt : std::optional<Heard>(std::move(h));
}

struct Partial { double place, db; };

// `reach`: how far the window smears one, in semitones at that place.
std::vector<Partial> partials(const Row& r, const std::vector<double>& reach)
{
    constexpr double kWeakest = -32, kRises = 8, kVoices = 2.6;
    std::vector<Partial> all, out;
    for (int i = 0; i < kRow; ++i) {
        if (r[i] < kWeakest) continue;
        const int far = std::max(kCells, int(std::ceil(reach[i] * kCells)));
        double left = i < far ? kNothing : r[i], right = i + far >= kRow ? kNothing : r[i];
        bool top = true;
        for (int k = 1; k <= far; ++k) {
            if (i - k >= 0) top &= r[i] >= r[i - k], left = std::min(left, r[i - k]);
            if (i + k < kRow) top &= r[i] > r[i + k], right = std::min(right, r[i + k]);
        }
        if (top && r[i] - std::max(left, right) >= kRises) all.push_back({ placeOf(i), r[i] });
    }
    // Detuned voices stand around the partial they belong to.
    for (const Partial& p : all)
        if (std::none_of(all.begin(), all.end(), [&](const Partial& q) { return q.db > p.db + 6 && std::fabs(q.place - p.place) < kVoices; })) out.push_back(p);
    return out;
}

double partialOf(const std::vector<Partial>& all, double fundamental, int number)
{
    double db = kNothing;
    for (const Partial& p : all)
        if (std::fabs(p.place - fundamental - semitones(number)) <= 0.6) db = std::max(db, p.db);
    return db;
}
// The loudest that is no multiple of it.
double strayOf(const std::vector<Partial>& all, double fundamental)
{
    double db = kNothing;
    for (const Partial& p : all) {
        double off = 100;
        for (int n = 1; n <= 32; ++n) off = std::min(off, std::fabs(p.place - fundamental - semitones(n)));
        if (off > (p.place - fundamental < 43 ? 0.6 : 1.2)) db = std::max(db, p.db);
    }
    return db;
}

// Where the fundamental is; with it missing an octave below the lowest partial.
std::optional<double> fundamentalOf(const std::vector<Partial>& all)
{
    constexpr double kThird = -14, kFifth = -16, kStray = -20;      // without odd partials it could as well be an octave higher
    const Partial& lowest = all.front();
    double others = kNothing;
    for (size_t i = 1; i < all.size(); ++i) others = std::max(others, all[i].db);
    if (std::max(lowest.db, others) < -3) return std::nullopt;      // the loudest is no tone
    const auto odd = [&](double at) { return partialOf(all, at, 3) >= kThird && partialOf(all, at, 5) >= kFifth; };
    if (odd(lowest.place - 12) && strayOf(all, lowest.place - 12) < kStray) return lowest.place - 12;
    const bool strongest = lowest.db >= others + 3;
    if (!strongest && !odd(lowest.place)) return std::nullopt;
    if (strayOf(all, lowest.place) > (strongest ? lowest.db - 10 : kStray)) return std::nullopt;
    return lowest.place;
}

} // namespace

std::optional<int> octavesFromNotes(const View& v, const std::vector<WrittenNote>& notes)
{
    if (v.frames <= 0 || v.channels <= 0 || v.sampleRate <= 0) return std::nullopt;
    std::vector<Heard> heard;
    for (const WrittenNote& n : alone(notes))
        if (std::optional<Heard> h = hear(v, n)) heard.push_back(std::move(*h));
    std::map<int, std::vector<const Heard*>> pitches;               // each counts once: a hi-hat has most of the notes of its drum kit
    for (const Heard& h : heard) pitches[h.pitch].push_back(&h);
    if (heard.size() < kFewestNotes || pitches.size() < kFewestPitches) return std::nullopt;

    const auto middle = [](const std::vector<Row>& rows) {
        Row out(kRow);
        for (int i = 0; i < kRow; ++i) {
            std::vector<double> at;
            for (const Row& r : rows) at.push_back(r[i]);
            out[i] = median(std::move(at));
        }
        return out;
    };
    std::vector<Row> each;
    std::vector<double> seconds, hz;
    for (const auto& [pitch, of] : pitches) {
        std::vector<Row> rows;
        for (const Heard* h : of) rows.push_back(h->row()), seconds.push_back(h->seconds), hz.push_back(h->hz);
        each.push_back(middle(rows));
    }
    Row all = middle(each);
    const double top = *std::max_element(all.begin(), all.end()), written = median(hz), looked = median(seconds);
    if (top < -20) return std::nullopt;                             // they have nothing in common
    std::vector<double> reach(kRow);
    for (int i = 0; i < kRow; ++i) all[i] -= top, reach[i] = semitones(1 + 2.5 / (looked * written * std::exp2(placeOf(i) / 12)));

    const std::vector<Partial> found = partials(all, reach);
    if (found.empty()) return std::nullopt;
    const std::optional<double> at = fundamentalOf(found);
    if (!at || looked * written * std::exp2(*at / 12) < 3.5) return std::nullopt;

    // Every note by itself: the lowest partial is there, in tune and loud, at most of the pitches.
    const double lowest = found.front().place;
    std::vector<double> places;
    size_t loud = 0, index = 0;
    for (const auto& [pitch, of] : pitches) {
        std::vector<double> here;
        for (const Heard* h : of)
            if (const std::optional<double> p = h->exactly(lowest)) here.push_back(*p);
        if (here.size() * 2 > of.size()) places.push_back(median(std::move(here)));
        const int cell = int(std::lround((lowest - kFrom) * kCells));
        const Row& r = each[index++];
        loud += *std::max_element(r.begin() + std::max(0, cell - 3), r.begin() + std::min(kRow, cell + 4)) > -26;
    }
    const double needed = kMostOfThem * double(pitches.size()), exact = median(places);
    if (double(places.size()) < needed || double(loud) < needed) return std::nullopt;
    if (double(std::count_if(places.begin(), places.end(), [&](double p) { return std::fabs(p - exact) < 0.4; })) < kMostOfThem * double(places.size())) return std::nullopt;
    const double off = exact + (*at - lowest);
    const int octaves = int(std::lround(off / 12));
    return std::fabs(off - 12 * octaves) <= 0.35 && std::abs(octaves) <= 3 ? std::optional<int>(octaves) : std::nullopt;
}

}  // namespace cunductor::measure
