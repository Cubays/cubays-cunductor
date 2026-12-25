// Playing for the client: from the cursor or a place, or a range once or as a cycle. After a range he gets his cursor, locators
// and cycle back, unless he has moved them; what is set for itself stays. While Cubase records it does nothing and lets go of
// what it had. UI thread.
#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "cunductor/transport.h"

namespace cunductor::requests {

struct Play {
    std::optional<double> from, to;     // quarter notes; `to` only with `from`: the end of a range
    bool cycle = false;                 // ... which is then played over and over
};

// The cursor, the locators and the cycle, to stay. What is left out is not touched.
struct Setting {
    std::optional<double> cursor, left, right;      // quarter notes; `right` only with `left`
    std::optional<bool> cycle;
};

class Playback {
public:
    struct Outside {
        std::function<void(int ms)> callMeIn;   // tick() is to be called then
        std::function<int64_t()> now;           // ms, never back
    };
    explicit Playback(Outside out) : out_(std::move(out)) {}

    // "" = begun, else "recording", "busy" or "unavailable". Cubase follows a moment later: see settled().
    std::string play(const Play& what);
    std::string stop();
    // `before`: how it was, without what a range of ours had set.
    std::string set(const Setting& what, host::Transport& before);
    void tick();

    bool settled() const;               // what was asked for last has happened, or failed() says not
    const std::string& failed() const { return failed_; }
    bool wasPlaying() const { return wasPlaying_; }     // before play() or stop(), and not a range of ours

private:
    enum class Phase { Idle, Setting, Starting, Running, Stopping, Restoring };
    struct His {
        bool cycle;
        double left, right, cursor;
    };

    void start(const host::Transport& now);
    void run(const host::Transport& now);
    void giveBackSettings(const host::Transport& now);
    void forget();
    void next(Phase phase, int ms);

    Outside out_;
    Phase phase_ = Phase::Idle;
    std::optional<Play> range_;         // ours, set and not given back
    std::optional<His> his_;            // as it was before our first range
    std::optional<double> from_;        // where the play that is being set up begins
    bool setOnly_ = false;              // ... or nothing is to be played, and the cursor is to go there
    bool stopAsked_ = false, wasPlaying_ = false;
    std::string failed_;
    uint64_t visit_ = 0;
    int64_t until_ = 0, lastAt_ = 0, stoppedAt_ = 0;
    double lastSeconds_ = 0;
};

// The one of the "play" request.
Playback& playback();
void usePlayback(Playback::Outside outside);    // a new one: tests bring their own clock
void dropPlayback();

} // namespace cunductor::requests
