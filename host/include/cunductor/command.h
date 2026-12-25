// Cubase's own commands, those of Edit > Key Commands, and the macros he has made there. UI thread.
#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/own_change.h"
#include "cunductor/song.h"

namespace cunductor::host {

std::string commandsMissing();      // "" = they can be listed and run here, else why not

struct Command {
    std::string category, name;             // English, the same in every language of Cubase
    std::string categoryShown, nameShown;   // in Cubase's language
    std::string keys;                       // "Ctrl+Q", "" = none
    bool macro = false;
};
std::vector<Command> commands();            // in Cubase's order
std::vector<Command> commandsOf(const Command& macro);      // in their order, without `keys`; other macros among them as such
std::optional<bool> canRun(const Command& c);               // would Cubase take it now; empty = it did not say
std::string frontWindow();                                      // the title of the window it goes to, "" = none, or it cannot be told

// A command on its way. It can wait for a dialog it has opened, so it goes on over many UI turns.
class CommandRun {
public:
    enum class Took { No, Yes, Nobody, Refused, Busy };     // No: it is not over. Nobody, Refused: nothing was done. Busy: nothing yet, later

    // NULL = refused, with why. One at a time. firstRowMs: how long its first row may take to come, for one that computes first.
    static std::unique_ptr<CommandRun> start(const Command& c, int firstRowMs, Outcome& refused);

    Took ask();                             // cheap, reads only
    std::string window() const;             // the title of a window that has opened since it began, "" = none
    const std::vector<uint64_t>& rows() const { return rows_; }     // its rows of the Edit History once it is over, the newest first
    OwnChange& change() { return change_; }     // ends with this

private:
    CommandRun() : change_({ .what = Own::What::Command }) {}

    OwnChange change_;
    uint64_t number_ = 0;
    Took took_ = Took::No;
    std::vector<uint64_t> rows_;
};

} // namespace cunductor::host
