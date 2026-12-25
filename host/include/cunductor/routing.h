// Where a mixer channel's sends and its output go. UI thread.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/chain.h"

namespace cunductor::host {

struct Destination {
    enum class Kind { None, Output, Group, Fx, SideChain, Other };
    Kind kind = Kind::None;
    std::string name;                       // "" = "No Bus"
    uint64_t channel = 0;                   // 0 = it has none, or not known
    int bus = 0;                            // tells two of one name apart while the project stays open
};
bool sameDestination(const Destination& a, const Destination& b);

struct Send {
    bool on = false, pre = false;
    double level = 0, max = 0;              // dB, -255 = silence
    std::string text;                       // the level as Cubase shows it, with dB
    Destination to;
};
int sendCount(uint64_t channel);            // 0 for a MIDI track and an output
std::optional<Send> readSend(uint64_t channel, int number);         // from 0
std::optional<Destination> outputOf(uint64_t channel);              // none = it has no output to choose
// What Cubase offers for that send, or with -1 for the output. Empty also while a menu or a list is open.
std::vector<Destination> destinations(uint64_t channel, int number);

// Which tracks have their output or a send on that channel, one that is switched off too.
struct Into {
    uint64_t track = 0;
    std::string name;
    int send = -1;                          // from 0, -1 = its output
};
std::vector<Into> goingInto(uint64_t channel);

struct SendChange {                         // empty = as it is
    std::optional<Destination> to;
    std::optional<double> level;
    std::optional<bool> on, pre;
};
ChainWritten writeSend(uint64_t channel, int number, const SendChange& want, bool tryOnly = false);
ChainWritten writeOutput(uint64_t channel, const Destination& to, bool tryOnly = false);

} // namespace cunductor::host
