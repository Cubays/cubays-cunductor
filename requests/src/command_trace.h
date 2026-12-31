// What one of Cubase's own commands has left in the two histories: both are looked at before it and after it. UI thread.
#pragma once
#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "cunductor/json.h"
#include "cunductor/what_changed.h"

namespace cunductor::requests {

class CommandTrace {
public:
    struct Rows {                                       // the newest first
        std::vector<host::ChangeRow> made, undone, redone;
    };

    CommandTrace();                                     // before it
    void read();                                        // after it

    const Rows& edit() const { return edit_; }
    const Rows& mixer() const { return mixer_; }
    bool none() const { return edit_.made.empty() && mixer_.made.empty(); }
    std::vector<uint64_t> mixerRows() const;
    std::string titles() const;                         // of what it made
    std::vector<uint64_t> tracks() const;               // that are named there, by their handles
    // {"changed":[..],"more","not_shown","undid":[titles],"redid":[titles],"entry":"none.."}
    Json told() const;

private:
    host::HistoryPointRef point_;
    std::set<uint64_t> editBefore_, mixerBefore_;
    Rows edit_, mixer_;
};

} // namespace cunductor::requests
