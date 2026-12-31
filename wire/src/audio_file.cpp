#include "cunductor/audio_file.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

namespace cunductor {
namespace {

constexpr double kSilent = 1e-4;        // -80 dB
constexpr size_t kFramesAtOnce = 16384;
constexpr int kMostChannels = 64;

uint64_t number(const uint8_t* p, int bytes, bool big)
{
    uint64_t v = 0;
    for (int i = 0; i < bytes; ++i) v = v << 8 | p[big ? i : bytes - 1 - i];
    return v;
}

// The 80-bit float AIFF keeps its sample rate in.
double extended(const uint8_t* p)
{
    const int exponent = (int)(number(p, 2, true) & 0x7FFF) - 16383 - 63;
    return std::ldexp((double)number(p + 2, 8, true), exponent);
}

double sampleAt(const uint8_t* p, int bytes, bool floats)
{
    if (floats) {
        if (bytes == 8) { double d; std::memcpy(&d, p, 8); return d; }
        float f;
        std::memcpy(&f, p, 4);
        return f;
    }
    if (bytes == 1) return (p[0] - 128) / 128.0;
    const int shift = 64 - 8 * bytes;
    return (double)((int64_t)(number(p, bytes, false) << shift) >> shift) / (double)(1ull << (8 * bytes - 1));
}

// Every sample of a WAV file: each(value, channel). false = it cannot be read, or `stop`.
template <class Each>
bool readThrough(const std::string& utf8, const AudioFile& a, const std::atomic<bool>* stop, Each each)
{
    if (a.aiff || a.channels > kMostChannels) return false;
    const int width = (a.bits + 7) / 8;
    if (a.floats ? width != 4 && width != 8 : width < 1 || width > 4) return false;
    std::ifstream file(pathOf(utf8), std::ios::binary);
    file.seekg((std::streamoff)a.dataAt);
    if (!file) return false;
    std::vector<uint8_t> block(kFramesAtOnce * (size_t)a.channels * (size_t)width);
    for (int64_t done = 0; done < a.frames;) {
        if (stop && *stop) return false;
        const size_t frames = (size_t)std::min<int64_t>(a.frames - done, (int64_t)kFramesAtOnce);
        if (!file.read((char*)block.data(), (std::streamsize)(frames * (size_t)a.channels * (size_t)width))) return false;
        const uint8_t* p = block.data();
        for (size_t f = 0; f < frames; ++f)
            for (size_t c = 0; c < (size_t)a.channels; ++c, p += width) each(sampleAt(p, width, a.floats), c);
        done += (int64_t)frames;
    }
    return true;
}

} // namespace

std::filesystem::path pathOf(const std::string& utf8) { return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())); }

std::optional<AudioFile> readAudioFile(const std::string& utf8)
{
    std::error_code ec;
    const std::filesystem::path path = pathOf(utf8);
    const uint64_t size = std::filesystem::file_size(path, ec);
    std::ifstream file(path, std::ios::binary);
    if (ec || !file || size < 12) return std::nullopt;
    const auto read = [&](uint64_t at, uint8_t* to, size_t bytes) {
        file.clear();
        file.seekg((std::streamoff)at);
        return (bool)file.read((char*)to, (std::streamsize)bytes);
    };
    const auto is = [](const uint8_t* p, const char* tag) { return std::memcmp(p, tag, 4) == 0; };

    uint8_t head[12];
    if (!read(0, head, sizeof head)) return std::nullopt;
    const bool wave = (is(head, "RIFF") || is(head, "RF64")) && is(head + 8, "WAVE");
    const bool aiff = is(head, "FORM") && (is(head + 8, "AIFF") || is(head + 8, "AIFC"));
    if (!wave && !aiff) return std::nullopt;

    AudioFile out;
    out.aiff = aiff;
    uint64_t data64 = 0, soundBytes = 0, blockAlign = 0;
    bool described = false, sound = false;
    for (uint64_t at = 12; at + 8 <= size;) {
        uint8_t chunk[8], body[40]{};
        if (!read(at, chunk, sizeof chunk)) break;
        uint64_t length = number(chunk + 4, 4, aiff);
        const uint64_t start = at + 8, there = size - start;
        const auto take = [&](uint64_t bytes) { return length >= bytes && there >= bytes && read(start, body, (size_t)bytes); };
        if (wave && is(chunk, "ds64") && take(16)) {
            data64 = number(body + 8, 8, false);
        } else if (wave && is(chunk, "fmt ")) {
            if (!take(16)) return std::nullopt;
            uint64_t tag = number(body, 2, false);
            out.channels = (int)number(body + 2, 2, false);
            out.sampleRate = (int)number(body + 4, 4, false);
            blockAlign = number(body + 12, 2, false);
            out.bits = (int)number(body + 14, 2, false);
            if (tag == 0xFFFE && take(26)) tag = number(body + 24, 2, false);      // WAVE_FORMAT_EXTENSIBLE
            out.floats = tag == 3;
            described = tag == 1 || tag == 3;
            if (!described) return std::nullopt;
        } else if (wave && is(chunk, "data")) {
            if (length == 0xFFFFFFFF && data64) length = data64;
            soundBytes = std::min(length, there);
            out.dataAt = start;
            sound = true;
        } else if (wave && is(chunk, "acid") && take(4)) {
            out.oneShot = body[0] & 1;
        } else if (aiff && is(chunk, "COMM")) {
            if (!take(18)) return std::nullopt;
            out.channels = (int)number(body, 2, true);
            out.frames = (int64_t)number(body + 2, 4, true);
            out.bits = (int)number(body + 6, 2, true);
            out.sampleRate = (int)std::lround(extended(body + 8));
            described = sound = true;
        }
        if (length > there) break;
        at = start + length + (length & 1);
    }
    if (!described || !sound || out.sampleRate <= 0 || out.channels <= 0) return std::nullopt;
    if (wave) out.frames = blockAlign ? (int64_t)(soundBytes / blockAlign) : 0;
    if (out.frames <= 0) return std::nullopt;
    return out;
}

bool Levels::silent() const
{
    return std::all_of(peak.begin(), peak.end(), [](double p) { return p <= kSilent; });
}

std::optional<Levels> measureLevels(const std::string& utf8, const std::atomic<bool>& stop)
{
    const std::optional<AudioFile> a = readAudioFile(utf8);
    if (!a) return std::nullopt;
    Levels out;
    out.peak.assign((size_t)a->channels, 0);
    out.rms.assign((size_t)a->channels, 0);
    const bool all = readThrough(utf8, *a, &stop, [&](double v, size_t c) {
        out.peak[c] = std::max(out.peak[c], std::fabs(v));
        out.rms[c] += v * v;
    });
    if (!all) return std::nullopt;
    for (double& r : out.rms) r = std::sqrt(r / (double)a->frames);
    return out;
}

std::optional<Sound> readSound(const std::string& utf8)
{
    return readSoundRange(utf8, 0, INT64_MAX);
}

std::optional<Sound> readSoundRange(const std::string& utf8, int64_t first, int64_t end)
{
    auto a = readAudioFile(utf8);
    if (!a || a->aiff || a->channels > kMostChannels || first < 0) return std::nullopt;
    if (end == INT64_MAX) end = a->frames;
    if (end <= first || end > a->frames) return std::nullopt;
    a->dataAt += uint64_t(first) * a->channels * ((a->bits + 7) / 8);
    a->frames = end - first;
    Sound out{ {}, a->sampleRate, a->channels };
    out.samples.reserve((size_t)a->frames * (size_t)a->channels);
    if (!readThrough(utf8, *a, nullptr, [&](double v, size_t) { out.samples.push_back((float)v); })) return std::nullopt;
    return out;
}

bool writeSound(const std::string& utf8, const Sound& sound)
{
    const uint32_t bytes = (uint32_t)(sound.samples.size() * sizeof(float)), frame = (uint32_t)(sound.channels * sizeof(float));
    std::vector<uint8_t> head;
    const auto text = [&](const char* four) { head.insert(head.end(), four, four + 4); };
    const auto put = [&](uint32_t v, int n) { for (int i = 0; i < n; ++i) head.push_back((uint8_t)(v >> (8 * i))); };
    text("RIFF"), put(36 + bytes, 4), text("WAVE"), text("fmt "), put(16, 4), put(3, 2), put((uint32_t)sound.channels, 2);
    put((uint32_t)sound.sampleRate, 4), put((uint32_t)sound.sampleRate * frame, 4), put(frame, 2), put(32, 2), text("data"), put(bytes, 4);
    std::error_code ec;
    if (std::filesystem::exists(pathOf(utf8), ec)) return false;
    std::ofstream out(pathOf(utf8), std::ios::binary);
    out.write((const char*)head.data(), (std::streamsize)head.size()).write((const char*)sound.samples.data(), (std::streamsize)bytes);
    out.close();
    return !out.fail();
}

} // namespace cunductor
