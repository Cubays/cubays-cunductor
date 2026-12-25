// What an audio event was cut into after the task, by him or by a later one: the pieces have other ids than the event had.
#pragma once
#include <vector>

#include "event_thing.h"
#include "old_and_new.h"

namespace cunductor::requests {

// From the left, where the event was. Empty = the event is there itself, nothing of it is, or nobody can tell.
std::vector<host::AudioEvent> piecesOf(Thing& event);

// Of a step that has given the event other values, those that every piece has taken along.
constexpr unsigned kOnPieces = kVolume | kFadeIn | kFadeOut | kPitch | kMute | kName;
OldAndNew::Now piecesNow(const Thing& event, const std::vector<host::AudioEvent>& pieces, unsigned fields, int step);
// The values of `to` on every piece; a fade only on the one at that end.
host::Outcome changePieces(const Thing& event, const std::vector<host::AudioEvent>& pieces, const Audio::State& to, unsigned fields);

} // namespace cunductor::requests
