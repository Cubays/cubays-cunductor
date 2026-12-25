// Rounds and the permission: which calls of a client belong to one message of the user, and whether they may change anything.
//
// A round begins with a client's first change, or before that when he presses "Allow this round", and lasts until the client says
// that it is done, or until it goes back. One that nobody ends closes by itself: the client is gone, another project is active, or it is silent for too
// long. Nothing a client sends opens the permission; it can only end it. No Cubase, no window, no clock of its own.
#pragma once
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>

#include "cunductor/panel.h"

namespace cunductor::requests {

// Who calls: one cunductor-mcp.exe, which an AI client starts for each conversation.
struct Client {
    uint32_t process = 0;
    std::string name;
};

struct Round {
    uint64_t id = 0;                // 1, 2, 3 ...
    Client client;
    uint64_t project = 0;
    int64_t startedMs = 0;          // wall clock
    std::string title, summary;     // the client's words; the title is its first task's until it gives one for all of it
    bool open = true;
    int64_t heardMs = 0;            // steady clock: when the client called last
    uint64_t wentWith = 0;          // it was put back because this older round was; 0 = not so
};

// Steady clock milliseconds.
inline constexpr int64_t kFirstChangeMs = 30 * 60 * 1000;   // a permission nobody has used yet: he may press it, then write his message
inline constexpr int64_t kSilenceMs = 10 * 60 * 1000;       // a client at work calls something far more often than that
inline constexpr int64_t kAsksAgainMs = 2 * 60 * 1000;      // a refused change so long after the last one belongs to another message

class Rounds {
public:
    explicit Rounds(std::function<void(const std::string&)> log) : log_(std::move(log)) {}

    void setMode(Mode m);
    Mode mode() const { return mode_; }

    // His button. For the client that has asked, else for the one that changes something first.
    void allow(int64_t now);
    // The same button while the round is on, or Stop: no further change of it.
    void takeBack();

    bool mayChange(uint32_t process) const;
    // A change was refused because of the mode. True = it is news to him: the panel may come up.
    bool ask(const Client& c, const std::string& title, int64_t now);
    // The round this change belongs to; a new one unless the client has one open. Only after mayChange().
    Round& join(const Client& c, uint64_t project, const std::string& title, int64_t now, int64_t wallMs);
    // The client says it is done. The round it was, empty = it had none.
    Round* finish(const Client& c, const std::string& summary, const std::string& title);

    void heard(uint32_t process, int64_t now);
    void projectChanged(uint64_t active);
    // Closes what nobody ends. `works`: a task of this client is still on its way.
    void tick(int64_t now, const std::function<bool(uint32_t process)>& alive, const std::function<bool(uint32_t process)>& works);
    bool watching() const { return allowed_ || asked_ || anyOpen(); }

    Permission permission() const;                  // without `working`
    const Round* find(uint64_t id) const;
    const std::deque<Round>& all() const { return rounds_; }        // oldest first
    // It goes back, and with that it is over: what its client changes next is another round, under the same permission.
    void wentBack(uint64_t id, uint64_t with);
    void forget(uint64_t id);                       // nothing is known of it any more

private:
    struct Allowed {
        Client client;              // process 0 = whoever changes something first
        int64_t heardMs = 0;
        bool used = false;
    };
    struct Asked {
        Client client;
        std::string what;
        int64_t atMs = 0;
    };

    bool anyOpen() const;
    Round* openOf(uint32_t process);
    void close(Round& r, const char* why);

    std::function<void(const std::string&)> log_;
    Mode mode_ = Mode::ReadOnly;
    std::optional<Allowed> allowed_;
    std::optional<Asked> asked_;
    std::deque<Round> rounds_;
    uint64_t last_ = 0;
};

} // namespace cunductor::requests
