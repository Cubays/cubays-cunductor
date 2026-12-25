#include "sound_block.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace cunductor::helper {
namespace {

constexpr int kRate = 24000;
constexpr double kPi = 3.14159265358979323846;

std::vector<float> mono(const measure::View& v)
{
    std::vector<float> out((size_t)std::min(v.frames, (int64_t)(kMostSeconds * v.sampleRate)));
    for (size_t i = 0; i < out.size(); ++i) {
        double sum = 0;
        for (int c = 0; c < v.channels; ++c) sum += v.samples[i * (size_t)v.channels + (size_t)c];
        out[i] = (float)(sum / v.channels);
    }
    return out;
}

// To kRate, with a windowed sinc that takes away what the lower rate cannot hold.
std::vector<float> resampled(const std::vector<float>& in, double rate)
{
    if (rate == kRate) return in;
    constexpr double kCrossings = 24;
    const double step = rate / kRate, cut = 0.95 * std::min(1.0, 1 / step), reach = kCrossings / cut;
    std::vector<float> out((size_t)((double)in.size() / step));
    for (size_t n = 0; n < out.size(); ++n) {
        const double at = (double)n * step;
        const int64_t from = std::max<int64_t>(0, (int64_t)std::ceil(at - reach)), to = std::min<int64_t>((int64_t)in.size() - 1, (int64_t)std::floor(at + reach));
        double sum = 0;
        for (int64_t i = from; i <= to; ++i) {
            const double d = (double)i - at, x = kPi * d * cut;
            sum += in[(size_t)i] * (std::fabs(x) < 1e-9 ? 1 : std::sin(x) / x) * (0.5 + 0.5 * std::cos(kPi * d / reach));
        }
        out[n] = (float)(sum * cut);
    }
    return out;
}

std::string wavOf(const std::vector<float>& samples)
{
    std::string out;
    const auto put = [&](uint32_t v, int bytes) {
        for (int i = 0; i < bytes; ++i) out += (char)(v >> (8 * i));
    };
    const uint32_t bytes = (uint32_t)samples.size() * 2;
    out.reserve(44 + bytes);
    out += "RIFF", put(36 + bytes, 4);
    out += "WAVEfmt ", put(16, 4), put(1, 2), put(1, 2), put(kRate, 4), put(kRate * 2, 4), put(2, 2), put(16, 2);
    out += "data", put(bytes, 4);
    for (const float s : samples) put((uint32_t)std::lround(std::clamp(s, -1.f, 1.f) * 32767), 2);
    return out;
}

std::string base64(const std::string& bytes)
{
    static const char kLetters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const size_t there = std::min<size_t>(3, bytes.size() - i);
        uint32_t v = 0;
        for (size_t k = 0; k < 3; ++k) v = v << 8 | (k < there ? (uint8_t)bytes[i + k] : 0);
        for (size_t k = 0; k < 4; ++k) out += k <= there ? kLetters[v >> (18 - 6 * k) & 63] : '=';
    }
    return out;
}

} // namespace

Json soundBlock(const measure::View& v)
{
    return Json::object().set("type", "audio").set("data", base64(wavOf(resampled(mono(v), v.sampleRate)))).set("mimeType", "audio/wav");
}

Json textBlock(std::string text) { return Json::object().set("type", "text").set("text", std::move(text)); }

} // namespace cunductor::helper
