// Cubase's own export: a WAV file for each of several mixer channels, all from the same start and equally long, in one go. It
// goes on after the call has returned, and nothing in the project changes. UI thread.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "cunductor/song.h"

namespace cunductor::host {

std::string mixdownMissing();       // "" = it can, else why not

enum class Heard {
    Channel,                        // each channel by itself: its plug-ins, fader and pan
    Dry,                            // without all that
    Groups,                         // and through the groups it goes to, with the FX channels it sends to; from here on one pass for each channel
    Mix,                            // and through the output
};
struct Mixdown {
    std::vector<uint64_t> channels;
    double start = 0, end = 0;      // quarter notes
    double tail = 0;                // seconds after the end; what the project plays there is in it
    int bits = 24;                  // 16, 24, 32 = floating point
    int sampleRate = 0;             // 0 = that of the project
    Heard heard = Heard::Channel;
    std::string folder;             // absolute; its last part may be missing. The files are called like the channels
    std::string lastName;           // but the last one like this, "" = like its channel too
};
struct MixdownFile {
    uint64_t channel = 0;
    std::string file;
    double seconds = 0;
    int sampleRate = 0, channels = 0, bits = 0;
};
struct MixdownJob {
    bool done = false;              // then what follows is filled in
    Outcome outcome;
    std::vector<MixdownFile> files; // in the order of the channels
    uint32_t ticket = 0, number = 0;    // ours and the core's
};
using MixdownRef = std::shared_ptr<const MixdownJob>;

MixdownRef mixdown(const Mixdown& what, Outcome& refused);      // NULL = not started, `refused` says why
bool ownMixdownRuns();              // what Cubase shows meanwhile is its own

bool projectHasFolder();
// A new folder for an export, "<project>\Mixdown\<name>", with a number behind the name where there is one. Only "Mixdown" is made.
// "" = nothing can be made there.
std::string newMixdownFolder(const std::string& name);

} // namespace cunductor::host
