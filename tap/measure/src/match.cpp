#include "cunductor/measure.h"
#include <cmath>

namespace cunductor::measure {

namespace {

std::vector<float> scaled(const View& v, double db)
{
    std::vector<float> out(v.samples, v.samples + v.frames * v.channels);
    if (db != 0) {
        const double g = std::pow(10.0, db / 20.0);
        for (float& x : out)
            x = float(x * g);
    }
    return out;
}

}  // namespace

Matched matchLoudness(const View& a, const View& b)
{
    Matched m;
    const Loudness la = loudness(a), lb = loudness(b);
    if (!std::isfinite(la.lufs) || !std::isfinite(lb.lufs)) {
        m.reason = !std::isfinite(la.lufs) && !std::isfinite(lb.lufs) ? "both are silent" : std::isfinite(la.lufs) ? "the second is silent" : "the first is silent";
        return m;
    }
    m.differenceLu = lb.lufs - la.lufs;
    (m.differenceLu > 0 ? m.gainDbB : m.gainDbA) = -std::abs(m.differenceLu);
    m.a = scaled(a, m.gainDbA);
    m.b = scaled(b, m.gainDbB);
    m.residualLu = loudness({ m.b.data(), b.frames, b.channels, b.sampleRate }).lufs
                 - loudness({ m.a.data(), a.frames, a.channels, a.sampleRate }).lufs;
    return m;
}

}  // namespace cunductor::measure
