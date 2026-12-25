// The notes a track plays, for whoever compares them with its sound.
#pragma once
#include "cunductor/json.h"

namespace cunductor::requests {

// Those that are heard between two places, from the left, as [start, end, pitch] in seconds from the first place on. Null: it has none,
// or patterns play there, whose notes depend on chance.
Json writtenNotes(uint64_t track, double from, double to);

} // namespace cunductor::requests
