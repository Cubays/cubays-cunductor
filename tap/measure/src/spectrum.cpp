#include "cunductor/measure.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include "fft.h"

namespace cunductor::measure {

namespace {
void accumulate(std::vector<std::complex<double>>& x, std::vector<double>& power)
{
    fft(x);
    for (size_t k = 1; k < x.size() / 2; ++k)
        power[k] += 2.0 * std::norm(x[k]);
    power.back() += std::norm(x[x.size() / 2]);
}
} // namespace

std::vector<Band> octaveBands(const View& v)
{
    std::vector<Band> bands;
    for (double hz = 31.25; hz <= 16000.0; hz *= 2)
        bands.push_back({ hz, -std::numeric_limits<double>::infinity() });
    if (v.frames <= 0 || v.channels <= 0 || v.sampleRate <= 0)
        return bands;

    // Averaged half-overlapping Hann windows. A buffer shorter than one window is windowed at its own length and zero padded.
    const size_t size = fftSize(0.17, v.sampleRate);
    const size_t used = size_t(std::min<int64_t>(int64_t(size), v.frames));
    const std::vector<double> w = hann(used);
    double windowPower = 0;
    for (double x : w)
        windowPower += x * x;
    std::vector<double> power(size / 2 + 1, 0.0);
    std::vector<std::complex<double>> x(size);
    int64_t windows = 0;
    for (int64_t at = 0; at + int64_t(used) <= v.frames; at += std::max<int64_t>(1, int64_t(used / 2))) {
        for (int c = 0; c < v.channels; ++c) {
            std::fill(x.begin(), x.end(), 0.0);
            for (size_t i = 0; i < used; ++i)
                x[i] = v.samples[(at + int64_t(i)) * v.channels + c] * w[i];
            accumulate(x, power);
        }
        ++windows;
    }
    const double scale = 1.0 / (double(size) * windowPower * double(windows) * v.channels);
    for (Band& b : bands) {
        double sum = 0;
        for (size_t k = 1; k < power.size(); ++k) {
            const double hz = double(k) * v.sampleRate / double(size);
            if (hz >= b.centreHz / std::sqrt(2.0) && hz < b.centreHz * std::sqrt(2.0))
                sum += power[k];
        }
        if (sum > 0)
            b.db = 10.0 * std::log10(sum * scale);
    }
    return bands;
}

std::vector<double> bandLevels(const View& v, const std::vector<FrequencyRange>& ranges)
{
    std::vector<double> values(ranges.size(), -std::numeric_limits<double>::infinity());
    if (!v.samples || v.frames <= 0 || v.channels <= 0 || v.sampleRate <= 0) return values;
    const size_t size = fftSize(0.17, v.sampleRate);
    const int64_t hop = int64_t(size / 2);
    std::vector<double> power(size / 2 + 1), window = hann(size);
    // At half overlap the two squared windows add to one. Include both partial
    // windows so a drum hit on a slice boundary is counted exactly once.
    for (double& w : window) w = std::sqrt(w);
    std::vector<std::complex<double>> x(size);
    for (int64_t at = -hop; at < v.frames; at += hop) {
        const int64_t first = std::max<int64_t>(0, at), end = std::min(v.frames, at + 2 * hop);
        for (int c = 0; c < v.channels; ++c) {
            std::fill(x.begin(), x.end(), 0.0);
            for (int64_t i = first; i < end; ++i)
                x[size_t(i - at)] = v.samples[i * v.channels + c] * window[size_t(i - at)];
            accumulate(x, power);
        }
    }
    const double scale = 1.0 / (double(size) * double(v.frames) * v.channels);
    for (size_t i = 0; i < ranges.size(); ++i) {
        double sum = 0;
        for (size_t k = 1; k < power.size(); ++k) {
            const double hz = double(k) * v.sampleRate / double(size);
            if (hz >= ranges[i].low && hz < ranges[i].high) sum += power[k];
        }
        if (sum > 0) values[i] = 10.0 * std::log10(sum * scale);
    }
    return values;
}

}  // namespace cunductor::measure
