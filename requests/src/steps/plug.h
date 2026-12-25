// A plug-in a step works on, and the plug-ins and sounds a client can name.
#pragma once
#include <cstdint>
#include <memory>
#include <string>

#include "cunductor/chain.h"
#include "cunductor/json.h"
#include "cunductor/parameter.h"
#include "list.h"
#include "thing.h"

namespace cunductor::requests {

struct Plug {
    ThingRef track;                 // none = a rack instrument, or something of the channel strip
    int slot = host::kInstrumentSlot;       // or one of an insert, or of a modulator, see modulation.h
    uint64_t device = 0;            // 0 = an earlier step has yet to load it, see `step`
    std::string identity, name;
    size_t step = 0;
    bool made = false;              // by this task
    host::Seat seat = host::Seat::Unknown;  // of one that is loaded: where it was found
};
using PlugRef = std::shared_ptr<Plug>;

// Its number; 0 = it is not there. A plug-in that we took out and put back keeps it. One that he has put into the slot himself is
// another one.
uint64_t deviceNow(const Plug& plug);
// For Step::check() only: before the first write the same plug-in in the same slot will do, and is the one that is meant from then on.
uint64_t deviceMeant(Plug& plug);

// An installed plug-in by the id of cunductor_find, or by its whole name where only one has it.
struct PluginMeant {
    std::optional<host::InstalledPlugin> plugin;
    const char* reason = "";        // without a plugin
    std::string why;
    Json choices;                   // [[id, name, maker], ...]
};
PluginMeant pluginMeant(const std::string& text, bool instrument);
std::string installedId(const std::string& identity);           // the id of cunductor_find

// A plug-in that is loaded, by the id of a reading tool.
struct PlugMeant {
    PlugRef plug;
    Words label;                    // "Comp (insert 3)", see names.h
    const char* reason = "";        // without a plug
    std::string why;
};
PlugMeant plugMeant(const std::string& id, TaskDraft& draft);
// The same for an insert or a modulator of a track, with what the step after this one will change.
struct InsertMeant : PlugMeant {
    host::Slot now;
};
InsertMeant insertMeant(const std::string& id, TaskDraft& draft, bool claims = true);     // claims the slot
InsertMeant modulatorMeant(const std::string& id, TaskDraft& draft, bool claims);

// An insert.move shifts what stands on other slots, and the slot numbers the client has read are no longer those of the track.
// So no step that fills or empties a slot follows one on the same track, and a move of a plug-in does not follow a step that
// takes it out: both are refused while the task is made, nothing is half done. The bypass goes by the plug-in and follows.
void markMoved(const ThingRef& track, TaskDraft& draft);
void markTakenOut(uint64_t device, TaskDraft& draft);
bool takenOut(uint64_t device, const TaskDraft& draft);
std::optional<MadeStep> afterMove(const ThingRef& track, const TaskDraft& draft);       // none = no move before it

void showWindow(Plug& plug);        // of an insert; the core opens no others

// "Insert 3", "Instrument", "Modulator 2", "Compressor" of the channel strip.
Words slotName(int slot);

} // namespace cunductor::requests
