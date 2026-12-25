// A step that gives one value of a track or part another one: a name, a place, a colour. Put back is the old value again.
#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "cunductor/step.h"
#include "thing.h"

namespace cunductor::requests {

struct OldAndNew {
    enum class Now { Old, New, Other, Gone };

    ThingRef thing;
    edit::Description shown;
    std::function<host::Outcome(bool wanted)> set;      // false = the old one again
    std::function<void(bool wanted)> known;             // what the other steps are to know of it, once it is set; or none
    std::function<Now()> now;
    Words other;                // what he did when it is neither: "the part was renamed"
    std::function<Words()> shows;                       // ... and what it is then, in the words of shown.old
    std::function<Words()> inTheWay;                    // what the old one cannot go back over, also when he agrees; "" or none = nothing
    bool locked = false;        // a locked part takes it too
    bool comesBack = true;      // false = see edit::undoBringsItBack
    // What does not come back with the old value, after Cubase's own Undo or after set(false).
    std::function<bool()> setAgain;                     // true = something was written
    std::function<Words()> missing;                     // what is not as it was all the same; "" = all is
};
std::unique_ptr<edit::Step> oldAndNew(OldAndNew value, std::shared_ptr<SongEdit> edit);

// A track or part that is deleted.
struct Deleted {
    ThingRef thing;
    edit::Description shown;
    std::function<host::Outcome()> remove;
    std::function<std::optional<bool>()> gone;          // empty = nobody can tell at the moment
    // For when Cubase's own Undo cannot bring it back any more; without them that is the only way.
    std::function<Words()> onlyByUndo;                  // "" = write() can
    std::function<host::Outcome()> write;               // it is there again as a copy
    // What Cubase's own Undo does not bring back with it.
    std::function<void()> note;                         // right before it is deleted
    std::function<bool()> setAgain;                     // true = something was written
    std::function<Words()> missing;                     // what is not as it was all the same; "" = all is
};
std::unique_ptr<edit::Step> deletion(Deleted deleted, std::shared_ptr<SongEdit> edit);

} // namespace cunductor::requests
