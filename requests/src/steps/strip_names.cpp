#include "strip_names.h"

#include <algorithm>
#include <iterator>

#include "cunductor/texts.h"

namespace cunductor::requests {
namespace {

const StripPlace kPlaces[] = {
    { host::kGateSlot, "gate", [] { return say("Gate"); } },
    { host::kCompressorSlot, "compressor", [] { return say("Compressor"); } },
    { host::kEqSlot, "eq", [] { return say("EQ"); } },
    { host::kToolsSlot, "tools", [] { return say("Tools"); } },
    { host::kSaturatorSlot, "saturation", [] { return say("Saturation"); } },
    { host::kLimiterSlot, "limiter", [] { return say("Limiter"); } },
    { host::kPreSlot, "pre", [] { return say("Pre"); } },
};

std::string plain(std::string_view s)
{
    std::string out;
    for (const char c : s)
        if (c != ' ' && c != '-' && c != '_') out += (char)tolower((unsigned char)c);
    return out;
}

} // namespace

const StripPlace* placeNamed(std::string_view word)
{
    const auto p = std::find_if(std::begin(kPlaces), std::end(kPlaces), [&](const StripPlace& x) { return word == x.word; });
    return p == std::end(kPlaces) ? nullptr : p;
}

const StripPlace* placeAt(int slot)
{
    const auto p = std::find_if(std::begin(kPlaces), std::end(kPlaces), [&](const StripPlace& x) { return slot == x.slot; });
    return p == std::end(kPlaces) ? nullptr : p;
}

bool alikeNames(std::string_view a, std::string_view b) { return plain(a) == plain(b); }

} // namespace cunductor::requests
