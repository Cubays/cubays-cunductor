// How the notes of a track are played, for cunductor_notes with "expression": true.
#pragma once
#include <cstdint>
#include <vector>

#include "cunductor/expression.h"
#include "cunductor/json.h"
#include "cunductor/song.h"
#include "cunductor/song_part.h"

namespace cunductor::requests {

// {"map","articulations":[{"name","for","group","text"}],"expressions":[{"name","values"}],"maps":[..],"slots"}: of the track.
// Without the core's service {"cannot_read"}.
Json expressionRead(uint64_t track, const std::vector<host::Expression>& offered, bool slots);
// [{"articulation","from","to"}]: what holds for ranges of the part; null = nothing.
Json rangesRead(uint64_t part, host::Bars& bars);
// [{"note":[pitch,bar,beat],"articulations","curves":[{"expression","points","in","thinned_from"}],"release"}]: only notes that have one of
// them; null = none has.
Json playedRead(uint64_t part, const std::vector<host::Note>& notes, const std::vector<host::Expression>& offered, host::Bars& bars);

} // namespace cunductor::requests
