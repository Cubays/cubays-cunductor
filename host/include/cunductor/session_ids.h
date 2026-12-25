// Short names for Cubays handles (CuTrack, CuDeviceId), the only form in which they leave Cubase. An id means the same track or
// plug-in for as long as it exists and is never given to another one; every project switch and
// every load of the mod starts over, because Cubays gives the same track another handle after a switch and back.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>

namespace cunductor::host {

class SessionIds {
public:
    explicit SessionIds(char prefix) : prefix_(prefix) {}

    std::string idFor(uint64_t handle);             // the same id for the same handle; "" for 0
    uint64_t find(std::string_view id) const;       // 0 = unknown or of an earlier session
    bool isOld(std::string_view id) const;          // well formed, but from before the last newSession: code::oldId
    void newSession(uint32_t tag);                  // forgets every id; tag differs from the one before

private:
    char prefix_;
    uint32_t tag_ = 0;
    uint32_t last_ = 0;
    std::unordered_map<uint64_t, uint32_t> numbers_;
    std::unordered_map<std::string, uint64_t> handles_;
};

} // namespace cunductor::host
