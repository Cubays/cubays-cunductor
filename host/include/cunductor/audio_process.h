// Cubase's Direct Offline Processing: what was done to the sound of an audio event, one process after the other, and more of it. The file
// stays as it is. UI thread. Not within an edit, see song.h: Cubase computes on after the call has returned and makes the row itself.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/audio_event.h"

namespace cunductor::host {

struct SoundProcess {
    enum class Kind { Other, Reverse, Gain, Normalize, Silence, InvertPhase, RemoveDc, StereoFlip, FadeIn, FadeOut, Envelope, Resample, TimeStretch, PitchShift };
    enum class Side { Both, Left, Right };                      // of InvertPhase
    enum class Flip { Swap, LeftToBoth, RightToBoth, Merge, Subtract };
    Kind kind = Kind::Other;
    double value = 0;               // Gain: dB. Normalize: the peak in dB. Resample: Hz. TimeStretch: 2 = twice as long. PitchShift: semitones
    bool loudness = false;          // of Normalize: `value` is LUFS
    Side side = Side::Both;
    Flip flip = Flip::Swap;
    std::string algorithm;          // of TimeStretch and PitchShift; "" = the usual one
    FadeShape shape;                // of FadeIn, FadeOut and Envelope: 0 = silent, 1 = as it is
    // Only read:
    std::string name;               // as Cubase calls it, also a plug-in
    bool plugin = false;
    bool off = false;               // bypassed in Cubase's window
    bool notDone = false;           // it is in the list, but not in the sound
};

std::string processesMissing();                             // "" = all of this can be done here, else why not
std::vector<SoundProcess> processesOf(uint64_t event);      // the first one done first
const std::vector<std::string>& stretchAlgorithms();        // that SoundProcess::algorithm can name

// Both are over once processesDone says so, one at a time. `later`: Cubase still computes another one. An event that shares its sound
// with others gets one of its own before, so that they stay as they are.
Outcome process(const std::vector<uint64_t>& events, const std::vector<SoundProcess>& with, const std::string& title);
Outcome unprocess(const std::vector<uint64_t>& events, const std::vector<int>& which, const std::string& title);    // places in processesOf
std::optional<Outcome> processesDone(uint64_t& row);        // empty = Cubase computes. row: for undoTo() of edit_history.h

} // namespace cunductor::host
