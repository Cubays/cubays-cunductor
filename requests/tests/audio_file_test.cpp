// What is read of a WAV or AIFF file, and its level.
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "cunductor/audio_file.h"
#include "check.h"

using namespace cunductor;
namespace fs = std::filesystem;

namespace {

struct Bytes {
    std::string s;
    Bytes& tag(const char* t) { s.append(t, 4); return *this; }
    Bytes& le(uint64_t v, int n) { for (int i = 0; i < n; ++i) s += (char)(v >> (8 * i)); return *this; }
    Bytes& be(uint64_t v, int n) { for (int i = n; i-- > 0;) s += (char)(v >> (8 * i)); return *this; }
};

std::string write(const fs::path& file, const Bytes& b)
{
    std::ofstream(file, std::ios::binary).write(b.s.data(), (std::streamsize)b.s.size());
    const std::u8string s = file.u8string();
    return std::string(s.begin(), s.end());
}

// One channel, `samples` as they are in the file.
Bytes wav(int format, int bits, const std::string& samples, bool odd = false)
{
    const int width = bits / 8;
    Bytes b;
    b.tag("RIFF").le(0, 4).tag("WAVE");
    if (odd) b.tag("junk").le(3, 4).le(0, 4);       // an odd chunk is followed by a byte of padding
    b.tag("fmt ").le(16, 4).le(format, 2).le(1, 2).le(48000, 4).le(48000 * width, 4).le(width, 2).le(bits, 2);
    b.tag("data").le(samples.size(), 4);
    b.s += samples;
    return b;
}

} // namespace

void audioFileTests()
{
    const fs::path folder = fs::temp_directory_path() / "cunductor-audio-file";
    fs::create_directories(folder);
    const std::atomic<bool> go{ false }, stop{ true };
    const auto near = [](double a, double b) { return std::fabs(a - b) < 1e-3; };
    const auto level = [&](const Bytes& b) { return measureLevels(write(folder / "a.wav", b), go); };
    const auto halfAndQuarter = [&](const std::optional<Levels>& l) { return l && near(l->peak[0], 0.5) && near(l->rms[0], std::sqrt((0.25 + 0.0625) / 2)) && !l->silent(); };

    Bytes s16, s24, s32, f32, u8;
    s16.le(16384, 2).le((uint16_t)-8192, 2);
    s24.le(0x400000, 3).le(0xE00000, 3);
    s32.le(0x40000000, 4).le(0xE0000000, 4);
    for (const float f : { 0.5f, -0.25f }) {
        uint32_t v;
        std::memcpy(&v, &f, 4);
        f32.le(v, 4);
    }
    u8.le(192, 1).le(96, 1);
    CHECK(halfAndQuarter(level(wav(1, 16, s16.s))) && halfAndQuarter(level(wav(1, 24, s24.s))) && halfAndQuarter(level(wav(1, 32, s32.s))));
    CHECK(halfAndQuarter(level(wav(3, 32, f32.s))) && halfAndQuarter(level(wav(1, 8, u8.s))) && halfAndQuarter(level(wav(1, 16, s16.s, true))));

    Bytes quiet;
    quiet.le(3, 2).le(0, 2);        // -81 dB
    CHECK(level(wav(1, 16, quiet.s))->silent());

    const std::string path = write(folder / "a.wav", wav(1, 16, s16.s));
    const std::optional<AudioFile> a = readAudioFile(path);
    CHECK(a && a->sampleRate == 48000 && a->channels == 1 && a->bits == 16 && a->frames == 2 && !a->aiff);
    CHECK(!measureLevels(path, stop));
    const auto oneShot = [&](int flags, size_t cut) {       // the chunk lies behind the samples
        Bytes b = wav(1, 16, s16.s);
        b.tag("acid").le(24, 4).le(flags, 4).le(0, 8).le(2, 4).le(0, 8);
        b.s.resize(b.s.size() - cut);
        return readAudioFile(write(folder / "b.wav", b));
    };
    CHECK(!a->oneShot && oneShot(5, 0)->oneShot && !oneShot(4, 0)->oneShot && oneShot(5, 0)->frames == 2 && oneShot(5, 30)->frames == 2);
    const std::optional<Sound> sound = readSound(path);
    CHECK(sound && sound->samples == (std::vector<float>{ 0.5f, -0.25f }) && sound->sampleRate == 48000 && sound->channels == 1 && sound->frames() == 2);

    Bytes aiff;                     // 44100 Hz as an 80-bit float
    aiff.tag("FORM").be(0, 4).tag("AIFF").tag("COMM").be(18, 4).be(2, 2).be(88200, 4).be(16, 2).be(0x400E, 2).be(0xAC44000000000000ull, 8).tag("SSND").be(8, 4).be(0, 8);
    const std::optional<AudioFile> f = readAudioFile(write(folder / "a.aif", aiff));
    CHECK(!readSound(folder.string() + "/a.aif"));
    CHECK(f && f->aiff && f->sampleRate == 44100 && f->channels == 2 && f->frames == 88200 && f->seconds() == 2.0);

    Bytes other;
    other.tag("RIFF").le(0, 4).tag("AVI ").le(0, 8);
    CHECK(!readAudioFile(write(folder / "a.avi", other)) && !readAudioFile(write(folder / "b.wav", wav(1, 16, ""))) && !readAudioFile(path + "x"));
    std::error_code ec;
    fs::remove_all(folder, ec);
}
