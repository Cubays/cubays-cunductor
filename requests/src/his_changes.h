// What he has changed in the open project, for a client that asks: the rows of Cubase's two histories, without those of ours as far as that can be told. Nothing of
// it is written to the disk. UI thread.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "changes_rows.h"
#include "cunductor/json.h"
#include "rounds.h"

namespace cunductor::requests {

class HisChanges {
public:
    // wroteBefore: an earlier load of the mod did, in this run of Cubase: rows there are can be ours.
    explicit HisChanges(std::function<uint64_t()> project, bool wroteBefore = false) : project_(std::move(project)), wroteBefore_(wroteBefore) {}

    void heard(const Rounds& rounds);               // after every answer to a client: where a new round begins

    // The answer to "changes", one UI turn after the other. since: "r7", "open", "" = the client's last round.
    // {"since":"r7","from":"14:20:11","changes":[{"what":"Volume","track","track_id","old","new","at","during_task"},{"what":"part muted","count":2,"names":[..],
    // "track","from_bar","to_bar",..},..],"more","not_shown":{"note added":31},"not_told":[..]}, ordered as in changes_told.h; {"state":"no_round"}. NULL when
    // no project is open.
    class Telling;
    std::shared_ptr<Telling> tell(const Rounds& rounds, uint32_t process, const std::string& since, size_t most);
    std::optional<Json> turn(Telling& t);

    void projectChanged();

private:
    struct Mark {
        host::HistoryPointRef point;                // NULL = since the project was opened
        int second = 0;
    };
    struct Book {                                   // of one project
        HistoryRows rows;
        std::map<uint64_t, Mark> rounds;            // when each began
        std::optional<Mark> begin;                  // what was before it can be ours
    };

    Book* book();                                   // of the active project, NULL = none
    void noteRounds(Book& b, const Rounds& rounds);

    std::function<uint64_t()> project_;             // the active one, 0 = none
    bool wroteBefore_;
    std::map<uint64_t, Book> books_;
};

} // namespace cunductor::requests
