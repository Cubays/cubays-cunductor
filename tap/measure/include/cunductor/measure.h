// Measurements and loudness-matched copies of plain sample buffers. Knows nothing about where the sound came from.
// Levels are in dB relative to full scale (a full-scale sine has peak 0 dB and RMS -3.01 dB); silence is -infinity.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace cunductor::measure {

// Interleaved samples, owned by the caller.
struct View {
    const float* samples = nullptr;
    int64_t frames = 0;
    int channels = 0;
    double sampleRate = 0;
};

struct Levels {
    double peakDb = 0;                 // highest sample of any channel (not true peak)
    double rmsDb = 0;                  // mean power of all channels
    std::vector<double> channelPeakDb;
    std::vector<double> channelRmsDb;
};
Levels levels(const View& v);

// Integrated loudness, ITU-R BS.1770-4, mono and stereo. Mono counts as one speaker: the same signal in two channels is 3 LU louder.
struct Loudness {
    double lufs = 0;
    bool gated = false;                // false: shorter than one 400 ms block or all of it below the gate, so a plain mean
};
Loudness loudness(const View& v);

// How a stereo sound sits between the speakers. Mono and silence: correlation 1, no sides, in the middle.
struct Stereo {
    double correlation = 1;            // 1 the same left and right, 0 nothing in common, below 0 it gets weaker in mono
    double sidesDb = 0;                // what differs left and right, against what both have: -infinity = mono
    double balanceDb = 0;              // power of the right channel against the left: above 0 it leans to the right
};
Stereo stereo(const View& v);          // of the first two channels

struct Band {
    double centreHz = 0;
    double db = 0;                     // power inside the band; the bands add up to about the RMS level
};
std::vector<Band> octaveBands(const View& v);     // 31.25 Hz to 16 kHz

struct FrequencyRange { double low, high; };
// Half-open Hz ranges, mean power in dBFS over exactly this slice, including its edges.
std::vector<double> bandLevels(const View& v, const std::vector<FrequencyRange>& ranges);

struct Onsets {
    std::vector<double> seconds;       // from the start of the buffer, typically within a few ms
    bool startsWithSound = false;      // sound is already there in the first milliseconds: it may have begun earlier
};
Onsets onsets(const View& v);

// A note as it is written, for a sound that plays it; the numbers of MIDI, 69 is 440 Hz.
struct WrittenNote {
    double start = 0, end = 0;         // seconds from the start of the buffer
    int pitch = 0;
};
// How many octaves above its notes the sound is (below: negative), 0 as they are written. None: not sure, as with fewer than four notes
// that sound alone or three pitches, with noise, chords, a sound that has a fifth or a strong octave in it, or one off by anything else.
std::optional<int> octavesFromNotes(const View& v, const std::vector<WrittenNote>& notes);

// Two copies at the loudness of the quieter one: the louder is turned down, so nothing can clip. The inputs are not touched.
struct Matched {
    std::vector<float> a, b;           // interleaved like the inputs; empty when reason is set
    double gainDbA = 0, gainDbB = 0;   // applied to the copies
    double differenceLu = 0;           // loudness of b minus a, as they really are
    double residualLu = 0;             // the same for the copies: about 0
    std::string reason;                // why they cannot be matched
};
Matched matchLoudness(const View& a, const View& b);

}  // namespace cunductor::measure
