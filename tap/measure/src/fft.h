#pragma once
#include <complex>
#include <vector>

namespace cunductor::measure {

// In-place radix-2 transform; the size must be a power of two.
void fft(std::vector<std::complex<double>>& x);

std::vector<double> hann(size_t n);

// Power of two nearest to seconds * rate.
size_t fftSize(double seconds, double rate);

}  // namespace cunductor::measure
