// The plug-ins of a mixer channel: which are installed, what its slots hold, loading and removing. UI thread.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "cunductor/words.h"

#include "cunductor/plugin_state.h"

namespace cunductor::host {

std::string chainMissing();                 // "" = plug-ins, sends and outputs can be changed here, else why not

struct InstalledPlugin {
    std::string identity;                   // the same on every computer
    std::string name, maker, category;
    bool instrument = false;
    bool off = false;                       // in Cubase's Plug-in Manager: it cannot be loaded
    bool modulator = false;                 // see modulation.h
};
// Every word in the name or the maker; "" = all. The best match first.
std::vector<InstalledPlugin> findInstalled(const std::string& words, bool instruments);
std::optional<InstalledPlugin> installed(const std::string& identity);

constexpr int kInstrumentSlot = -1;         // the inserts are 0, 1, 2 .. from the top

struct Slot {
    uint64_t device = 0;                    // 0 = empty
    std::string identity, name;
    bool on = true, bypassed = false;
    bool missing = false;                   // not on this computer: it has no settings to keep
    Words lost;                             // what hangs on it and no load brings back, in words; "" = nothing
    Words lostForGood;                      // ... without what can be kept and written anew: its automation, its side-chain, what modulates it or it modulates
    bool automated = false;                 // a parameter of it has a curve
};
std::optional<Slot> readSlot(uint64_t channel, int slot);   // none = the channel has no such slot
int insertSlots(uint64_t channel);
std::vector<int> pluginSlots(uint64_t channel);             // the instrument, the inserts and the modulators, not the channel strip
std::optional<int> slotOf(uint64_t channel, uint64_t device);       // one of these

// What became of a change of a slot, a send or an output.
struct ChainWritten {
    enum class How {
        Done,                               // proves nothing: read it back
        NotNow,                             // nothing was changed, he has to end something first
        Refused,                            // nothing was changed
        Emptied,                            // the old plug-in is out, the new one did not come
        NoSettings,                         // the plug-in is there, without the settings it was to get
        CannotTell,
    };
    How how = How::Refused;
    Words why;
    uint64_t device = 0;                    // of a slot: what it holds now
};

struct PluginLoad {
    std::string identity;
    uint64_t replaces = 0;                  // what the slot holds; 0 = it is empty
    bool on = true, bypassed = false;
    KeptState state;                        // NULL = as Cubase starts it
    uint64_t again = 0;                     // the plug-in this is, which was taken out before: it keeps its number. 0 = a new one
};
// Cubase does not answer until the plug-in is there: up to 11 seconds have been seen.
// `tryOnly`: everything is checked and nothing is done.
ChainWritten loadPlugin(uint64_t channel, int slot, const PluginLoad& want, bool tryOnly = false);
ChainWritten removePlugin(uint64_t channel, int slot, uint64_t device, bool tryOnly = false);

// Cubase has yet to note a change in the MixConsole History. A change of a slot and one of a value must not meet there: between the
// two this has to be over.
bool mixPending();

// The switches of an insert slot, as his click on them. The track is the one it is on.
enum class InsertSwitch { On, Bypass };
bool turnInsert(uint64_t track, uint64_t device, InsertSwitch which, bool on);

} // namespace cunductor::host
