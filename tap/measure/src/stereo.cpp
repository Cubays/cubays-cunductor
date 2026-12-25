#include "cunductor/measure.h"
#include <cmath>
#include <limits>

namespace cunductor::measure {

namespace {

// Neither side of it may be silence: then one is infinitely more than the other, or both are nothing.
double ratioDb(double of, double against)
{
    constexpr double kInfinite = std::numeric_limits<double>::infinity();
    if (of <= 0)
        return against > 0 ? -kInfinite : 0;
    return against > 0 ? 10.0 * std::log10(of / against) : kInfinite;
}

}  // namespace

Stereo stereo(const View& v)
{
    double left = 0, right = 0, both = 0, middle = 0, sides = 0;
    if (v.channels >= 2)
        for (int64_t i = 0; i < v.frames; ++i) {
            const double l = v.samples[i * v.channels], r = v.samples[i * v.channels + 1];
            left += l * l;
            right += r * r;
            both += l * r;
            middle += (l + r) * (l + r);
            sides += (l - r) * (l - r);
        }
    if (left + right <= 0)
        return { 1, -std::numeric_limits<double>::infinity(), 0 };
    return { left > 0 && right > 0 ? both / std::sqrt(left * right) : 0, ratioDb(sides, middle), ratioDb(right, left) };
}

}  // namespace cunductor::measure
