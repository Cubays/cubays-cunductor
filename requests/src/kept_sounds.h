// The settings a plug-in had by his hand and that went when a round was taken back with his consent. They are nowhere in Cubase's
// history, so a step can load them again by an id, like a sound of cunductor_find. UI thread.
#pragma once
#include <string>

#include "cunductor/plugin_state.h"
#include "cunductor/words.h"

namespace cunductor::requests {

struct KeptSound {
    Words name;                     // as he reads it
    host::KeptState state;          // NULL = none has that id (any more)
};
// "k-3", good until the mod stops; the oldest go first. "" = there is nothing to keep.
std::string keepSound(Words name, host::KeptState state);
KeptSound keptSound(const std::string& id);
void dropKeptSounds();

} // namespace cunductor::requests
