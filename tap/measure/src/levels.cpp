#include "cunductor/measure.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace cunductor::measure {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kSilence = -std::numeric_limits<double>::infinity();

double powerDb(double p) { return p > 0 ? 10.0 * std::log10(p) : kSilence; }

struct Biquad {
    double b0, b1, b2, a1, a2;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    double operator()(double x)
    {
        double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        if (std::abs(y) < 1e-30)    // or silence after sound fades into denormals, which are many times slower
            y = 0;
        x2 = x1; x1 = x;
        y2 = y1; y1 = y;
        return y;
    }
};

// The two K-weighting stages. BS.1770 lists coefficients for 48 kHz only; these are the analogue prototypes behind them, so any
// rate works (at 48 kHz they give the listed numbers).
Biquad shelf(double rate)
{
    const double k = std::tan(kPi * 1681.974450955533 / rate), q = 0.7071752369554196;
    const double vh = std::pow(10.0, 3.999843853973347 / 20.0), vb = std::pow(vh, 0.4996667741545416);
    const double a0 = 1.0 + k / q + k * k;
    return { (vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0,
             2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
}

Biquad highpass(double rate)
{
    const double k = std::tan(kPi * 38.13547087602444 / rate), q = 0.5003270373238773;
    const double a0 = 1.0 + k / q + k * k;
    return { 1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
}

double lufsOf(double power) { return power > 0 ? -0.691 + 10.0 * std::log10(power) : kSilence; }

}  // namespace

Levels levels(const View& v)
{
    Levels out;
    double total = 0, top = 0;
    for (int c = 0; c < v.channels; ++c) {
        double sum = 0, peak = 0;
        for (int64_t i = 0; i < v.frames; ++i) {
            const double x = v.samples[i * v.channels + c];
            sum += x * x;
            peak = std::max(peak, std::abs(x));
        }
        const double mean = v.frames ? sum / double(v.frames) : 0;
        out.channelPeakDb.push_back(powerDb(peak * peak));
        out.channelRmsDb.push_back(powerDb(mean));
        total += mean;
        top = std::max(top, peak);
    }
    out.peakDb = powerDb(top * top);
    out.rmsDb = powerDb(v.channels ? total / v.channels : 0);
    return out;
}

Loudness loudness(const View& v)
{
    if (v.frames <= 0 || v.channels <= 0 || v.sampleRate <= 0)
        return { kSilence, false };
    // Summed weighted power in 100 ms steps; a gating block is four of them.
    const int64_t step = std::max<int64_t>(1, std::llround(v.sampleRate * 0.1));
    std::vector<double> steps(size_t(v.frames / step), 0.0);
    double all = 0;
    for (int c = 0; c < v.channels; ++c) {
        Biquad s = shelf(v.sampleRate), h = highpass(v.sampleRate);
        for (int64_t i = 0; i < v.frames; ++i) {
            const double y = h(s(v.samples[i * v.channels + c]));
            all += y * y;
            if (size_t at = size_t(i / step); at < steps.size())
                steps[at] += y * y;
        }
    }
    std::vector<double> blocks;
    for (size_t i = 0; i + 4 <= steps.size(); ++i)
        blocks.push_back((steps[i] + steps[i + 1] + steps[i + 2] + steps[i + 3]) / double(4 * step));

    const auto meanAbove = [&](double gate) {
        double sum = 0;
        size_t n = 0;
        for (double p : blocks)
            if (lufsOf(p) > gate) { sum += p; ++n; }
        return n ? sum / double(n) : 0.0;
    };
    const double absolute = meanAbove(-70.0);
    if (absolute <= 0)
        return { lufsOf(all / double(v.frames)), false };
    return { lufsOf(meanAbove(std::max(-70.0, lufsOf(absolute) - 10.0))), true };
}

}  // namespace cunductor::measure
