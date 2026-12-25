// The values whose change stands in no history of Cubase: mute, solo, the faders and outputs of MIDI channels, expression maps, instruments and the
// presets chosen in their windows. They are read once and then compared with what they were. Some 5 ms each in a real project, so a
// pass is spread over UI turns. UI thread.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "cunductor/mixer.h"
#include "cunductor/own_change.h"

namespace cunductor::requests {

struct ValueChange {
    int second = 0;                 // of the day, when it was seen
    std::string what;               // "mute", "solo", "volume", "pan", "MIDI output", "expression map", "instrument", "rack instrument", "sound"
    uint64_t channel = 0, device = 0;
    std::string track, plugin;      // by name, as they were then
    std::string old, now;           // of a sound: its preset
};

class WatchedValues {
public:
    explicit WatchedValues(std::function<int64_t()> steadyMs) : steadyMs_(std::move(steadyMs)) {}

    void begin();                   // a pass over all of them
    bool turn();                    // one UI turn of it; true = it is over
    void peek();                    // at once, of the channels a pass has read, as many as fit into a UI turn: mute, solo, instrument
    bool passing() const { return passing_; }
    int64_t passedMs() const { return passedMs_; }      // steady clock: when the last pass was over
    std::optional<int> since() const { return since_; } // the second at which all were known for the first time

    // Around a write of ours: his change from before it is still found, and ours is none.
    void before(const host::Own& own);
    void after(const host::Own& own);

    const std::vector<ValueChange>& changes() const { return changes_; }        // the newest last
    std::vector<std::string> untold() const;            // plug-ins whose sound is not compared, each with why
    bool waited() const { return waited_; }             // sounds were left out in the last pass because Cubase plays

private:
    bool readOn();
    void peekOn();
    struct Channel {
        std::string name;
        std::optional<host::MixSwitches> switches;
        std::optional<bool> midi;                       // its fader leaves no row
        std::optional<std::string> volume, pan, output, map;
        std::optional<std::string> instrument;          // "" = it has none
        bool soloOurs = false;                          // a solo of ours may have taken it along
    };
    struct Sound {
        std::string name;
        uint64_t channel = 0;
        std::optional<std::string> preset;
        std::string untold;
        double ms = 0;
        int64_t readMs = 0;
        std::optional<int64_t> ours;                    // when we wrote to it, until it has been read again
    };

    void note(const char* what, uint64_t channel, std::string old, std::string now, uint64_t device = 0, std::string plugin = {});
    void readChannel(uint64_t channel);
    void readSwitches(uint64_t channel);
    void readFaders(uint64_t channel);
    void readMap(uint64_t channel);
    void readInstrument(uint64_t channel);
    void readRack();
    void readSound(uint64_t device);
    void eachOf(const host::Own& own);
    void commandRan();

    std::function<int64_t()> steadyMs_;
    std::map<uint64_t, Channel> channels_;
    std::map<uint64_t, Sound> sounds_;
    std::optional<std::set<uint64_t>> rack_;
    uint64_t peeked_ = 0;                               // where the next peek goes on
    std::vector<uint64_t> todo_, devices_;              // of this pass, from the back
    std::set<uint64_t> met_;                            // the plug-ins of this pass
    bool passing_ = false, waited_ = false;
    int64_t passedMs_ = 0;
    std::optional<int> since_;
    std::vector<ValueChange> changes_;
};

} // namespace cunductor::requests
