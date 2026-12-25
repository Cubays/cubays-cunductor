// What he has changed in the open project, for the clients: the rows of Cubase's histories that are not ours, and the values that
// stand in none. Nothing of it is written to the disk. UI thread.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "changes_rows.h"
#include "changes_values.h"
#include "cunductor/json.h"
#include "rounds.h"

namespace cunductor::requests {

class ChangeWatch final : public host::OwnListener {
public:
    struct Outside {
        std::function<int64_t()> steadyMs;
        std::function<uint64_t()> project;          // the active one, 0 = none
        std::function<void(int ms)> callMeIn;       // tick() in about ms; a later call replaces the one before
        std::function<bool()> mayRead;              // Cubase is not in the middle of something
        bool wroteBefore = false;                   // an earlier load of the mod did, in this run of Cubase: rows there are can be ours
    };
    explicit ChangeWatch(Outside outside) : out_(std::move(outside)) { host::listenToOwn(this); }
    ~ChangeWatch() { host::listenToOwn(nullptr); }

    // Off: he is asked nothing about, so heard() is 0, and only what stands in Cubase's histories is told. On again the values begin
    // from here.
    void setOn(bool on);

    // After every answer to a client: how many changes of his it has not asked for yet. `over`: its round is.
    int heard(const Rounds& rounds, uint32_t process, bool over);

    // The answer to "changes", one UI turn after the other. since: "r7", "open", "" = the client's last round, or from where it has
    // not asked yet when that is earlier: the changes that heard() counts.
    // {"since":"r7","from":"14:20:11","changes":[{"what":"Volume","track","track_id","old","new","at"},..],"more","not_told":[..]}, the newest
    // first; {"state":"no_round"}. NULL when no project is open.
    class Telling;
    std::shared_ptr<Telling> tell(const Rounds& rounds, uint32_t process, const std::string& since, size_t most);
    std::optional<Json> turn(Telling& t);

    void tick();
    void projectChanged();

    void before(const host::Own& own) override;
    void after(const host::Own& own) override;

private:
    struct Mark {
        host::HistoryPointRef point;                // NULL = since the project was opened
        size_t values = 0;                          // so many of WatchedValues::changes were there
        int second = 0;
        int64_t ms = 0;                             // steady clock
    };
    struct Count {
        Mark since;
        std::optional<HistoryRows::Reading> reading;
        int64_t nextMs = 0;                         // when it is counted again
        double listMs = 0;                          // so long the lists of rows took
        int count = 0;
    };
    struct Book {                                   // of one project
        explicit Book(std::function<int64_t()> steadyMs) : values(std::move(steadyMs)) {}
        HistoryRows rows;
        WatchedValues values;
        std::map<uint64_t, Mark> rounds;            // when each began
        std::map<uint32_t, Count> clients;          // since when each has not asked
        bool wanted = false;                        // a pass over the values
        bool passed = false;
        std::optional<Mark> begin;                  // what was before it can be ours
    };

    Book* book();                                   // of the active project, NULL = none
    Mark mark(const Book& b) const;
    void noteRounds(Book& b, const Rounds& rounds);
    void want(Book& b, int ms);
    static std::vector<Json> lines(const Book& b, const HistoryRows::Reading& r, const Mark& since);

    Outside out_;
    bool on_ = true;
    std::map<uint64_t, Book> books_;
};

} // namespace cunductor::requests
