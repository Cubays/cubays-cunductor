// The places of the channel strip, the EQ and the Pre section, as a client names them and as he reads them.
#pragma once
#include <optional>
#include <string>
#include <string_view>

#include "cunductor/strip.h"
#include "cunductor/words.h"

namespace cunductor::requests {

struct StripPlace {
    int slot;                       // see strip.h
    const char* word;               // "compressor"
    Words (*shown)();
};
const StripPlace* placeNamed(std::string_view word);        // NULL = there is none
const StripPlace* placeAt(int slot);
constexpr char kPlaceWords[] = "\"gate\", \"compressor\", \"tools\", \"saturation\" or \"limiter\"";      // those that take a module

// Whether two names are the same apart from case, spaces and dashes: "make up" is "MakeUp".
bool alikeNames(std::string_view a, std::string_view b);

} // namespace cunductor::requests
