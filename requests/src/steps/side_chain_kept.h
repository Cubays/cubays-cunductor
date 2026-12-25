// What goes into the side-chain of a plug-in, and its switch. Cubase empties the sends when the plug-in goes, and one that is loaded has the
// switch off: a step that takes one out keeps both, and sets them again for the one it loads in its place on the way back.
#pragma once
#include <cstdint>
#include <vector>

#include "cunductor/side_chain.h"
#include "cunductor/words.h"

namespace cunductor::requests {

class KeptSideChain {
public:
    void keep(uint64_t channel, int slot);              // right before the plug-in goes
    bool empty() const { return !on_ && sources_.empty(); }
    // For what is in the slot now. One write at each call, for Cubase has to note the last one first; Cubase takes a source only while the
    // switch is on. begin(), then again and again until true: all is done.
    void begin() { next_ = 0, missed_ = {}; }
    bool write(uint64_t channel, int slot);
    Words missed() const { return missed_; }            // what did not come back; "" = all did

private:
    struct Source {
        host::SideChainSource of;
        host::Send was;
    };
    bool on_ = false;
    std::vector<Source> sources_;
    size_t next_ = 0;                                   // the switch, then the sources, then the switch again when it was off
    Words missed_;
};

} // namespace cunductor::requests
