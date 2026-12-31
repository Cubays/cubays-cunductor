// The shared copies of a part, for the client: what is written into one of them is in all.
#pragma once
#include <cstdint>
#include <vector>

#include "cunductor/json.h"
#include "cunductor/track_names.h"

namespace cunductor::requests {

// [{"track":"t-..","name":"Bass Low","parts":["m-..", ..],"more":3}, ..]
Json sharedResult(const std::vector<uint64_t>& parts, const host::TrackNames& names);

} // namespace cunductor::requests
