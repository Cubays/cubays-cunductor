// What a modulator moves or a Quick Control points to, or is to, as a client says it: {"plugin":"p-..","parameter":12}, {"value":"volume"}, {"value":"send","send":2}.
#pragma once
#include <memory>
#include <optional>
#include <string>

#include "cunductor/json.h"
#include "cunductor/modulation.h"
#include "plug.h"

namespace cunductor::requests {

struct ModulationTarget {
    ThingRef track;
    host::ModulatedValue::Kind kind = host::ModulatedValue::Kind::Volume;
    PlugRef plug;                   // of a parameter
    uint32_t number = 0;            // the VST3 ParamID, or the send, from 0
    Words label;                    // "Volume", "Send 2", "Plain EQ (insert 1), Band 1 Frequency"
    const char* reason = "";        // without a track
    std::string why;

    std::string key() const;                                    // for TaskDraft::claim()
    std::optional<host::ModulatedValue> now() const;            // none = it is not there
};
ModulationTarget targetMeant(const Json& args, const ThingRef& track, TaskDraft& draft);

// How it is moved: "depth", "polarity" and "on"; `before` has what is not said.
struct ModulationHow {
    double depth = 0;
    bool bothWays = true, on = true;

    bool operator==(const ModulationHow& o) const;
};
std::string howMeant(const Json& args, const std::optional<ModulationHow>& before, ModulationHow& out);      // "" = it is read, else why not
Words howText(const ModulationHow& how);                             // "30 %, Unipolar"

Json valueRead(const host::ModulatedValue& value);               // in the same keys, "value":"other" for what none of them says
Json modulationsRead(uint64_t modulator);                       // for the reading requests
// Those that point to something. ofTrack: `device` is its channel, else a plug-in, whose own parameters they are. In quick_control_set.cpp.
Json quickControlsRead(uint64_t device, bool ofTrack);

} // namespace cunductor::requests
