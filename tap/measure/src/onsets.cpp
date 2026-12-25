#include "cunductor/measure.h"
#include <algorithm>
#include <cmath>
#include "fft.h"

namespace cunductor::measure {

// Rise of the compressed spectrum from one 5 ms step to the next, peaks picked above a moving median, then each time is moved to
// where the level really starts to climb.
Onsets onsets(const View& v)
{
    Onsets out;
    if (v.frames <= 0 || v.channels <= 0 || v.sampleRate <= 0)
        return out;
    std::vector<double> mono(size_t(v.frames), 0.0);
    for (int64_t i = 0; i < v.frames; ++i)
        for (int c = 0; c < v.channels; ++c)
            mono[size_t(i)] += v.samples[i * v.channels + c] / double(v.channels);

    const int64_t ms = std::max<int64_t>(1, std::llround(v.sampleRate / 1000.0));
    const auto energy = [&](int64_t from, int64_t to) {
        double e = 0;
        from = std::max<int64_t>(from, 0);
        to = std::min<int64_t>(to, v.frames);
        for (int64_t i = from; i < to; ++i)
            e += mono[size_t(i)] * mono[size_t(i)];
        return to > from ? e / double(to - from) : 0.0;
    };
    constexpr double kFloor = 1e-7;    // -70 dB: quieter sound is not counted as an event
    out.startsWithSound = energy(0, 3 * ms) > kFloor;

    const size_t size = fftSize(0.0213, v.sampleRate);
    const int64_t hop = 5 * ms;
    const std::vector<double> w = hann(size);
    // Third-octave bands, so that one low note weighs as much as a bright one.
    std::vector<size_t> edges;
    for (double hz = 40; hz < std::min(18000.0, v.sampleRate / 2); hz *= std::cbrt(2.0)) {
        const size_t bin = std::max<size_t>(1, size_t(std::lround(hz * double(size) / v.sampleRate)));
        if (edges.empty() || bin > edges.back())
            edges.push_back(bin);
    }
    // Past its ends the sound is mirrored: a cut through a held note must not look like an attack.
    const auto sampleAt = [&](int64_t at) {
        at = std::abs(at);
        if (at >= v.frames)
            at = std::max<int64_t>(0, 2 * (v.frames - 1) - at);
        return mono[size_t(std::min(at, v.frames - 1))];
    };
    std::vector<std::complex<double>> x(size);
    std::vector<double> last, flux;
    // Step n looks at the window that ends at (n + 1) * hop; the window before the sound only fills last.
    for (int64_t end = 0; end <= v.frames; end += hop) {
        for (size_t i = 0; i < size; ++i)
            x[i] = sampleAt(end - int64_t(size) + int64_t(i)) * w[i];
        fft(x);
        std::vector<double> now;
        for (size_t e = 0; e + 1 < edges.size(); ++e) {
            double p = 0;
            for (size_t k = edges[e]; k < edges[e + 1]; ++k)
                p += std::norm(x[k]);
            now.push_back(std::log1p(1000.0 * std::sqrt(p) * 4.0 / double(size)));
        }
        if (!last.empty()) {
            double rise = 0;
            for (size_t e = 0; e < now.size(); ++e)
                rise += std::max(0.0, now[e] - last[e]);
            flux.push_back(rise / double(now.size()));
        }
        last = std::move(now);
    }

    const int reach = 20;              // steps the median looks to each side (100 ms)
    const int apart = 8;               // 40 ms between two events
    int64_t previous = -1;
    for (int n = 0; n < int(flux.size()); ++n) {
        std::vector<double> near(flux.begin() + std::max(0, n - reach), flux.begin() + std::min<int>(int(flux.size()), n + reach + 1));
        std::nth_element(near.begin(), near.begin() + near.size() / 2, near.end());
        if (flux[n] < near[near.size() / 2] * 2.0 + 0.1)
            continue;
        bool top = true;
        for (int m = std::max(0, n - apart); m < std::min<int>(int(flux.size()), n + apart + 1) && top; ++m)
            top = flux[m] < flux[n] || (flux[m] == flux[n] && m >= n);
        if (!top)
            continue;
        const int64_t end = (n + 1) * hop, from = end - int64_t(size);
        double high = 0;
        for (int64_t at = from; at < end; at += ms)
            high = std::max(high, energy(at, at + ms));
        const double before = energy(from - 5 * ms, from);
        if (high <= kFloor)
            continue;
        int64_t at = std::max<int64_t>(from, 0);
        while (at < end && energy(at, at + ms) < before + (high - before) * 0.1)
            at += ms;
        // Sound that is there from the first sample on: startsWithSound says so, its start is not known.
        if ((out.startsWithSound && at < 3 * ms) || (previous >= 0 && at - previous < apart * hop / 2))
            continue;
        out.seconds.push_back(double(at) / v.sampleRate);
        previous = at;
    }
    return out;
}

}  // namespace cunductor::measure
