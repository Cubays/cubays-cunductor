// How long one UI turn of a read may take: short enough that neither a mouse move nor the meters notice.
#pragma once
#include <chrono>

namespace cunductor::host {

class Slice {
public:
    using Clock = std::chrono::steady_clock;
    static inline Clock::time_point (*now)() = Clock::now;      // the tests have a clock of their own
    bool over() const { return now() - start_ >= std::chrono::milliseconds(8); }

private:
    Clock::time_point start_ = now();
};

} // namespace cunductor::host
