// The rows of Cubase's histories, and which of them are his. What Cunductor has written is known by what it wrote and when: the rows
// of the MixConsole History do not say who made them, and those of the Edit History only until another project was active.
// Reading what a row holds takes 1 to 3 ms and more, so it is read once and spread over UI turns. UI thread.
#pragma once
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "cunductor/own_change.h"
#include "cunductor/what_changed.h"

namespace cunductor::requests {

// One value, and who has moved it.
struct Moved : host::MixChange {
    bool ours = false;
};

class HistoryRows {
public:
    struct Row {
        host::ChangeRow row;
        bool ours = false;                          // all of it
        std::vector<Moved> moves;                   // of the MixConsole History
        std::vector<host::EditItem> items;          // of the Edit History
    };
    // The rows that differ from a point, the oldest first, while they are read.
    struct Reading {
        std::optional<std::vector<host::ChangeRow>> mixer, edit;    // empty = that history cannot be read
        size_t next = 0;
    };

    Reading begin(const host::HistoryPointRef& since);
    bool turn(Reading& r);                          // one UI turn; true = all is known, of old rows of the Edit History only the title
    std::vector<Row> rows(host::History which, const Reading& r) const;     // his, and those of ours that he undid or did again

    void before(const host::Own& own);
    void after(const host::Own& own);
    void learn(size_t most);                        // which of the newest rows are ours

private:
    struct Note {
        host::Own own;
        bool used = false;
        std::vector<std::pair<uint64_t, uint32_t>> panners;     // of a pan: those it has moved, device and tag
    };
    struct Read {
        uint64_t state = 0;
        std::vector<Moved> moves;
        bool ours = false;                          // when it has none to tell
    };

    void readMoves(const host::ChangeRow& row);
    bool claim(const host::MixChange& c, int second);

    std::set<uint64_t> ours_, tookBack_;            // rows of the Edit History; the second: we undid them
    std::set<uint64_t> undoneBefore_;               // while we undo: what he had undone
    std::set<uint64_t> commands_, mixTookBack_, mixUndoneBefore_;       // the same of the MixConsole History, for Cubase's own commands
    std::deque<Note> notes_;                        // the newest last
    std::map<uint64_t, Read> moves_;
    std::map<uint64_t, std::vector<host::EditItem>> items_;
};

} // namespace cunductor::requests
