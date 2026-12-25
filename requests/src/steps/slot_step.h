// A slot of a mixer channel gets another plug-in, or none: what instrument.set, insert.add, insert.replace, insert.remove, strip.set and
// channel.copy do.
#pragma once
#include <memory>
#include <string>

#include "plug.h"
#include "sound_write.h"

namespace cunductor::requests {

struct SlotChange {
    PlugRef plug;                   // its track and slot, and what goes in; identity "" = the slot is emptied. Its device once it is there
    host::Slot old;                 // as he reads it; empty on a track that is still to be made
    SoundRef sound;                 // NULL = as the plug-in starts
    struct Start {                  // ... or as another one is, in the same call that loads it
        bool on = true, bypassed = false;
        host::KeptState state;
        Words like;                 // the track it is copied from
    } start;
};
std::unique_ptr<edit::Step> slotStep(SlotChange change);

} // namespace cunductor::requests
