// What a WAV or AIFF file says about its sound, how loud a WAV file is, and its samples. Reads the disk, knows nothing of Cubase.
// Both programs need it: the mod for what it imports and renders, cunductor-mcp.exe for what a client listens to.
#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace cunductor {

std::filesystem::path pathOf(const std::string& utf8);

struct AudioFile {
    int sampleRate = 0, channels = 0, bits = 0;
    int64_t frames = 0;
    bool aiff = false, floats = false;
    bool oneShot = false;           // a WAV file that says in its ACID chunk that it is a single sound, not a loop
    uint64_t dataAt = 0;            // of a WAV file: where its samples begin
    double seconds() const { return sampleRate > 0 ? (double)frames / sampleRate : 0; }
};
std::optional<AudioFile> readAudioFile(const std::string& utf8);    // none = not such a file, or it cannot be read

struct Levels {
    std::vector<double> peak, rms;  // of each channel, 1 = full scale
    bool silent() const;            // no channel gets above -80 dB
};
// The samples of a WAV file, read through: not for the UI thread. None = not a WAV file of plain or float samples, or `stop`.
std::optional<Levels> measureLevels(const std::string& utf8, const std::atomic<bool>& stop);

// A peak that reads 0.0 dB (one decimal) or more is at full scale. The client is told so, of a listening and of a render alike.
inline bool clips(double peakDb) { return std::round(peakDb * 10) >= 0; }
constexpr char kClips[] = "It clips: the peak is at 0 dB.";

struct Sound {
    std::vector<float> samples;     // one frame after the other, 1 = full scale
    int sampleRate = 0, channels = 0;
    int64_t frames() const { return channels > 0 ? (int64_t)samples.size() / channels : 0; }
    double seconds() const { return sampleRate > 0 ? (double)frames() / sampleRate : 0; }
};
std::optional<Sound> readSound(const std::string& utf8);      // of the same files
// Read only [first, end) from a WAV preview.
std::optional<Sound> readSoundRange(const std::string& utf8, int64_t first, int64_t end);
bool writeSound(const std::string& utf8, const Sound& sound);      // a new WAV file of floats; false = it is not there

} // namespace cunductor
