// What modulates a plug-in, or what a modulator modulates. Cubase cuts it when the one or the other goes: a step that takes one out keeps
// it, and sets it again on the way back.
#pragma once
#include <cstdint>
#include <optional>
#include <vector>

#include "cunductor/modulation.h"
#include "cunductor/words.h"

namespace cunductor::requests {

class KeptModulation {
public:
    void keep(uint64_t channel, uint64_t device);       // right before it goes; 0 = nothing goes
    bool empty() const { return all_.empty(); }
    // One write at each call, for Cubase has to note the last one first. begin(), then again and again until true: all is done.
    void begin() { next_ = 0, missed_ = {}; }
    bool write();
    Words missed() const { return missed_; }            // what did not come back; "" = all did

private:
    struct One {
        host::Modulation of;
        std::optional<double> setting;                  // of the parameter: the settings of the plug-in have it where it was moved to
    };
    uint64_t device_ = 0;
    std::vector<One> all_;
    size_t next_ = 0;
    Words missed_;
};

} // namespace cunductor::requests
