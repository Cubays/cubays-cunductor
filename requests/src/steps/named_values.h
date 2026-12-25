// "values":[["Drive","2 dB"],["Mix","40 %"]]: what a client sets by name in a module of the channel strip or in a modulator, one that is
// loaded or one its step loads.
#pragma once
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "cunductor/chain.h"
#include "list.h"
#include "strip_modules.h"
#include "strip_values.h"

namespace cunductor::requests {

using NamedValues = std::vector<std::pair<std::string, std::string>>;
std::string readNamed(const Json& values, NamedValues& out);        // "" = they are read, else why not
// Of a module that is still to be loaded; `known` NULL = nobody can tell before it is there. none = `values` has them.
std::optional<MadeStep> namedForNew(const StripModule* known, const NamedValues& asked, std::vector<StripValue>& values);
// ... and of one that is there; `bypass`: null = as it is.
std::optional<MadeStep> namedOf(const std::string& module, const std::vector<host::ParameterPlace>& all, const NamedValues& asked, const Json& bypass, std::vector<StripValue>& values);

// The step for them, after settle(). `noun` counts it, `target`: the track, then what they are in.
struct NamedChange {
    ThingRef track;
    int slot = 0;
    std::string identity;
    bool loads = false;             // the step before this one puts it there
    std::vector<StripValue> values;
};
MadeStep namedStep(NamedChange change, const std::vector<host::ParameterPlace>& all, Words noun, std::vector<Words> target, const TaskDraft& draft);

} // namespace cunductor::requests
