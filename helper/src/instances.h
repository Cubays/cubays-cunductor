// The Cubase programs running in this Windows session.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace cunductor::helper {

struct Instance {
    std::string id;             // c<process id>-<start time>: a later program with the same process id has another one
    uint32_t pid = 0;
    std::string program;        // "Cubase 16"
    std::string started;        // local time, "2026-12-22 14:05"
};

std::vector<Instance> findInstances();
bool stillRunning(const Instance& i);

// "Cubase 16.exe" yes, "CubaseHelper.exe" no.
bool isCubaseProgram(const std::wstring& exe);

} // namespace cunductor::helper
