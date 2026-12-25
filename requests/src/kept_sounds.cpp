#include "kept_sounds.h"

#include <deque>
#include <utility>

namespace cunductor::requests {
namespace {

constexpr size_t kMost = 32;            // one can have some megabytes

std::deque<std::pair<std::string, KeptSound>> g_kept;
int g_last = 0;

} // namespace

std::string keepSound(Words name, host::KeptState state)
{
    if (!state) return {};
    if (g_kept.size() >= kMost) g_kept.pop_front();
    g_kept.push_back({ "k-" + std::to_string(++g_last), { std::move(name), std::move(state) } });
    return g_kept.back().first;
}

KeptSound keptSound(const std::string& id)
{
    for (const auto& [known, sound] : g_kept)
        if (known == id) return sound;
    return {};
}

void dropKeptSounds() { g_kept.clear(); }

} // namespace cunductor::requests
