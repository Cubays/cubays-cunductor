// Why nothing would be heard of a channel now, for those who render: what is muted, by its name.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "cunductor/words.h"

namespace cunductor::requests {

constexpr const char* kMutedItself = "it is muted";

// Why Cubase would play nothing of it now, "" = nothing speaks against it.
std::string silenced(uint64_t channel);
// A group or the output on its way that is muted: a track is silent through it, and Cubase mostly mutes it along. "" = none is.
Words mutedOnTheWay(uint64_t channel);
// The last one of these, nearest to the speakers, by its name: Cubase has muted along what goes into it. "" = none is.
std::string mutedAlongWith(uint64_t channel);
// With an output muted every track that goes to it reads as muted, and the tracks would be blamed; with a mute that came with the
// project they do not, and are silent only through the mix. "" = no such case.
Words mutedOutput(const std::vector<uint64_t>& channels, bool throughMix);
// The outputs that are muted themselves, by their names.
std::vector<std::string> mutedOutputs();

} // namespace cunductor::requests
