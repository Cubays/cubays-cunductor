// The automation curves of a plug-in's parameters. Cubase takes them out with the plug-in and no load brings them back: a step
// that takes one out keeps them, and writes them to the one it loads in its place on the way back.
#pragma once
#include <cstdint>
#include <vector>

#include "cunductor/automation.h"
#include "cunductor/words.h"

namespace cunductor::requests {

class KeptCurves {
public:
    void keep(uint64_t track, uint64_t device);        // right before it goes
    bool empty() const { return curves_.empty(); }
    // To `device`, which is in its place now, as one row of the Edit History, and Read as it was. False = none of them is back.
    bool write(uint64_t track, uint64_t device, const Words& row) const;

private:
    struct One {
        uint32_t param;
        std::vector<host::CurvePoint> points;
        bool read;
    };
    std::vector<One> curves_;
};

} // namespace cunductor::requests
