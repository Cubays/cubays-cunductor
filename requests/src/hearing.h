// Which control of a plug-in he means: he moves it by hand, and the client is told which parameter that is. Nothing is changed and no
// Quick Control is pointed anywhere. One at a time; it ends by itself. UI thread.
#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/json.h"
#include "cunductor/parameter.h"

namespace cunductor::requests {

class Hearing {
public:
    struct Outside {
        std::function<void(int ms)> callMeIn;       // tick() is to be called then
        std::function<int64_t()> now;               // ms, never back
    };
    explicit Hearing(Outside out) : out_(std::move(out)) {}
    ~Hearing() { end("stopped"); }

    // Its id; "" = none of the plug-ins can be heard. What ran before is over. `of`: the plug-in or the track, by its name.
    std::string begin(const std::vector<uint64_t>& plugins, const std::string& of);
    void tick();
    void stop() { end("stopped"); }
    std::string waitsFor() const { return did_ == "waiting" ? of_ : std::string(); }        // the name from begin()
    // "did": "waiting" (then "over" is false), "shown", "nobody" (the time is over), "gone", "stopped", or "forgotten".
    Json told(const std::string& id) const;

private:
    struct Taken {
        host::ParameterPlace place;
        double before = 0, now = 0;
        int64_t since = 0;                          // it has been at `now`
    };
    void end(const char* did);

    Outside out_;
    int count_ = 0;
    std::vector<uint64_t> plugins_;                 // that are listened to
    std::string of_;
    int64_t until_ = 0;
    std::optional<Taken> taken_;
    std::string did_;                               // "" = none yet
};

void useHearing(Hearing::Outside outside);          // for the tests
void tickHearing();
std::string hearingWaitsFor();                      // for the panel; "" = nobody waits for a control
void dropHearing();                                 // for the end of the mod

} // namespace cunductor::requests
