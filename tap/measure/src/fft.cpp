#include "fft.h"
#include <cmath>

namespace cunductor::measure {

namespace { constexpr double kPi = 3.14159265358979323846; }

void fft(std::vector<std::complex<double>>& x)
{
    const size_t n = x.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(x[i], x[j]);
    }
    // One after the other of the same size, thousands of them in a song: the factors are kept.
    static thread_local std::vector<std::complex<double>> w;
    if (w.size() != n / 2) {
        w.resize(n / 2);
        for (size_t i = 0; i < w.size(); ++i)
            w[i] = std::polar(1.0, -2.0 * kPi * double(i) / double(n));
    }
    for (size_t len = 2; len <= n; len <<= 1)
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k) {
                const auto a = x[i + k], b = x[i + k + len / 2] * w[k * (n / len)];
                x[i + k] = a + b;
                x[i + k + len / 2] = a - b;
            }
}

std::vector<double> hann(size_t n)
{
    std::vector<double> w(n);
    for (size_t i = 0; i < n; ++i)
        w[i] = 0.5 - 0.5 * std::cos(2.0 * kPi * double(i) / double(n));
    return w;
}

size_t fftSize(double seconds, double rate)
{
    return size_t(1) << size_t(std::lround(std::log2(std::max(64.0, seconds * rate))));
}

}  // namespace cunductor::measure
