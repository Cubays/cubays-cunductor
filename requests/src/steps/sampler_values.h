// The controls of the Sampler Control as a client and he name them, and the values between what a client writes and what the host takes.
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "cunductor/json.h"
#include "cunductor/sampler.h"
#include "cunductor/words.h"

namespace cunductor::requests {

struct SamplerName {
    enum class Unit { Key, Switch, Choice, Whole, Percent, Place, Pan, Ms, Db, Hz };      // Place: percent of the sound, or a time in it
    host::SamplerControl control;
    const char* name;               // as the Sampler Control shows it, in every language
    const char* parameter;          // as the plug-in names it, for automation and as another name; "" = it is none
    Unit unit;
    double min, max;
    double usual;                   // on a sound that was just loaded
    const char* choices = "";       // "Normal|Reverse"
};
const std::vector<SamplerName>& samplerNames();     // in the order they are read
const SamplerName* samplerNamed(std::string_view name);         // NULL = there is none
const SamplerName& samplerNameOf(host::SamplerControl control);

// "C2", "One-Shot", "-6 dB", "200 ms".
Words samplerText(const SamplerName& n, double value);
bool sameSampler(const SamplerName& n, double a, double b);     // to what Cubase keeps of it

// The client's text for a value. Without one: `why`, with a full stop, and what it can be. seconds: of the sound, 0 = not known.
struct SamplerMeant {
    std::optional<double> value;
    std::string why;
    Json choices;
};
SamplerMeant samplerMeant(const SamplerName& n, const std::string& text, double seconds);

std::string nameOfFile(const std::string& file);       // without its folder, cleaned
bool sameOnDisk(const std::string& a, const std::string& b);        // one file, however the two paths are written

// For the reading requests: the sound in one line, and everything.
Json samplerShort(uint64_t track);      // null = it cannot be read
Json samplerWhole(uint64_t track);

} // namespace cunductor::requests
