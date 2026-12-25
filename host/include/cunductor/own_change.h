// What Cunductor writes itself, for the one who has to tell it from what he does. Every function of this piece that changes the
// project holds an OwnChange while it writes. UI thread.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/mixer.h"

namespace cunductor::host {

struct Own {
    enum class What {
        Mix,            // volume, pan, mute or solo of a channel
        Parameter,      // of a plug-in
        Slot,           // a plug-in goes into an insert or the instrument slot, out of it or somewhere else, or its bypass
        Route,          // a send or the output
        Sound,          // all settings of a plug-in
        MidiOut,
        ExpressionMap,  // of a track
        Edit,           // a row of the Edit History
        Undo,           // rows of ours went with Cubase's Undo
        Command,        // one of Cubase's own: it can change anything
    };
    What what = What::Edit;
    uint64_t channel = 0, device = 0;               // 0 = not about one
    MixValue value = MixValue::Volume;              // of Mix
    std::vector<uint64_t> others;                   // channels Cubase takes along
    std::optional<double> to;                       // 0..1, the value as it was asked for
    std::string text;                               // the same as Cubase shows it
    bool modulated = false;                         // a modulator moves it: the row then holds where it was at that moment
    std::vector<uint64_t> rows;                     // of Command: those it made in the MixConsole History
    int began = 0, ended = 0;                       // see secondNow
};

class OwnListener {
public:
    virtual void before(const Own& own) = 0;
    virtual void after(const Own& own) = 0;

protected:
    ~OwnListener() = default;
};
void listenToOwn(OwnListener* listener);            // NULL = nobody

class OwnChange {
public:
    explicit OwnChange(Own own);
    ~OwnChange();
    OwnChange(const OwnChange&) = delete;
    OwnChange& operator=(const OwnChange&) = delete;

    void drop() { dropped_ = true; }    // its end is told to nobody, and nothing more is asked of Cubase

    Own own;

private:
    bool dropped_ = false;
};

} // namespace cunductor::host
