// The rows of Cubase's two histories that he has made. Those of the Edit History say which are ours, but only until another project
// was active, so that is remembered. Those of the MixConsole History do not: all are told, and which came while we wrote.
// Reading what a row holds takes 1 to 3 ms and more, so it is read once and spread over UI turns. UI thread.
#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <vector>

#include "cunductor/what_changed.h"

namespace cunductor::requests {

class HistoryRows {
public:
    struct Row {
        host::ChangeRow row;
        bool during = false;                        // of the MixConsole History, and it came while we wrote
        std::vector<host::MixChange> moves;         // of that one
        std::vector<host::EditItem> items;          // of the Edit History
    };
    // The rows that differ from a point, the oldest first, while they are read.
    struct Reading {
        std::optional<std::vector<host::ChangeRow>> mixer, edit;    // empty = that history cannot be read
        size_t next = 0;
    };

    Reading begin(const host::HistoryPointRef& since);
    bool turn(Reading& r);                          // one UI turn; true = all is known, of old rows of the Edit History only the title
    std::vector<Row> rows(host::History which, const Reading& r) const;
    void learn(size_t most);                        // which of the newest rows are ours

private:
    struct Read {
        uint64_t state = 0;
        std::vector<host::MixChange> moves;
    };
    std::set<uint64_t> ours_;                       // rows of the Edit History
    std::map<uint64_t, Read> moves_;
    std::map<uint64_t, std::vector<host::EditItem>> items_;
};

} // namespace cunductor::requests
