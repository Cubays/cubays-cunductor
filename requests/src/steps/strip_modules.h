// The modules of the channel strip and what can be set in them, also while none is loaded: Cubase tells the values of a module only
// once it is there. As Cubase 16.0.10 has them; without what only its window needs. One that is not here is asked when it is loaded.
#pragma once
#include <optional>
#include <span>
#include <string>

#include "cunductor/json.h"

namespace cunductor::requests {

struct ModuleValue {
    const char* name;
    const char* unit;               // "" = none; of a switch or a list: the choices, "Low Pass|Band Pass|High Pass"
    double min, max;                // both 0 = a switch or a list
    const char* starts;             // as a new module has it
};
struct StripModule {
    const char* place;              // see strip_names.h
    const char* name;
    std::span<const ModuleValue> values;
};
std::span<const StripModule> stripModuleList();
const StripModule* moduleCalled(const std::string& name);       // NULL = not known here

// "" = the module takes that text for that value, else why not, with a full stop.
std::string whyNot(const StripModule& module, const std::string& name, const std::string& text);
std::string valueName(const StripModule& module, const std::string& name);       // as Cubase writes it
Json valuesOf(const StripModule& module);           // [["Drive", "1 to 6 dB", "1 dB"], ...]: name, what it can be, what it is at first

} // namespace cunductor::requests
