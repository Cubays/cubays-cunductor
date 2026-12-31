// What the rows of Cubase's two histories say: which value, part or track, from what to what. Reading only. UI thread.
#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace cunductor::host {

std::string changesMissing();       // "" = the histories can be read here, else why not

enum class History { Mixer, Edit };

// Where both histories of the active project stand, to ask for what came after it.
struct HistoryPoint;
using HistoryPointRef = std::shared_ptr<const HistoryPoint>;
HistoryPointRef historyPoint();     // NULL = cannot be told
int secondNow();                    // of the day, by the clock the rows go by
std::string editsAt();              // another one after whatever happens in the Edit History, and cheap; "" = cannot be told

struct ChangeRow {
    uint64_t row = 0, state = 0;    // `state` is another one when Cubase has added to the row
    std::string title;              // as Cubase shows it
    int second = 0;                 // of the day
    bool done = true;               // false = undone: Redo does it again
    bool ours = false;              // of the Edit History only, and not after a project switch
};
// The newest first; with a point only what differs from it. Empty = the history cannot be read now.
std::optional<std::vector<ChangeRow>> changeRows(History which, const HistoryPointRef& since = {}, size_t most = 100000);

struct MixChange {
    bool value = false;             // else only what the title says: a plug-in loaded, moved, removed, a preset applied
    bool parameter = false;         // of a plug-in
    bool gone = false;              // the plug-in, send or channel is not there any more
    bool fader = false;             // the volume of a channel
    uint64_t device = 0, channel = 0, track = 0;    // 0 = not known
    uint32_t tag = 0;               // which value of the device
    std::optional<double> old, now; // 0..1
    std::string channelName, deviceName, name;      // of today; "" = not known
    std::string oldText, nowText;   // as Cubase shows them, "" = not to be had
};
std::optional<std::vector<MixChange>> mixChanges(uint64_t row);

struct EditItem {
    std::string what;               // "part deleted", "note changed" ...
    int count = 1;                  // of things without a name
    uint64_t track = 0;             // 0 = not in the project now
    std::string name, oldName, part, trackName, fromTrack;
};
// Empty list = Cubase's title says all there is.
std::optional<std::vector<EditItem>> editItems(uint64_t row);

// What only Cubase's title says of a row in which something was "changed".
enum class Titled { Other, Muted, Unmuted, Volume };
Titled titled(const std::string& title);

} // namespace cunductor::host
