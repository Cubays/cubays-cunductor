// Where bars meet that did not meet before: the curves that jump there.
#pragma once
#include <cstdint>
#include <vector>

#include "cunductor/json.h"

namespace cunductor::requests {

// Onto `out`, for the curves of these tracks that are heard (Read is on): "curves_jump": [{"track","curve","name","at":[bar,beat],
// "before","after"},..], place by place, and "more_curves_jump", how many are left out. places: quarter notes, from the left. No jump =
// no key.
void curvesThatJump(Json& out, const std::vector<uint64_t>& tracks, const std::vector<double>& places);

} // namespace cunductor::requests
