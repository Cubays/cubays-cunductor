// Notes outside the borders of their part: Cubase keeps them and does not play them. A step leaves them alone unless it
// names them, and says how many there are.
#pragma once
#include <functional>
#include <memory>

#include "cunductor/song.h"
#include "cunductor/song_part.h"
#include "thing.h"

namespace cunductor::requests {

// `n` and the borders counted from the same place.
inline bool inPart(const host::Note& n, double start, double end) { return n.start >= start - host::kSamePlace && n.start < end - host::kSamePlace; }

// For MadeStep::found of a step that writes notes: the count as it is now, once `wrote` is true; nothing when there is none.
std::function<Json()> outsideNotes(ThingRef part, std::shared_ptr<const bool> wrote);

} // namespace cunductor::requests
