#include "changes_places.h"

#include <algorithm>
#include <iterator>

#include "cunductor/audio_event.h"
#include "cunductor/song_part.h"

namespace cunductor::requests {

std::vector<ChangePlaces::Thing> ChangePlaces::called(uint64_t track, const std::string& name)
{
    const auto [at, isNew] = on_.try_emplace(track);
    if (isNew && track) {
        for (const uint64_t id : host::partsOf(track))
            if (std::optional<host::Part> p = host::readPart(id)) at->second.push_back({ p->start, p->end, std::move(p->name) });
        for (host::AudioEvent& e : host::eventsOf(track)) at->second.push_back({ e.start, e.end, std::move(e.name), e.volume });
    }
    std::vector<Thing> all;
    std::copy_if(at->second.begin(), at->second.end(), std::back_inserter(all), [&](const Thing& t) { return t.name == name; });
    return all;
}

std::optional<std::pair<int, int>> ChangePlaces::bars(const std::vector<Thing>& of)
{
    if (of.empty()) return std::nullopt;
    const auto first = std::min_element(of.begin(), of.end(), [](const Thing& a, const Thing& b) { return a.start < b.start; });
    const auto last = std::max_element(of.begin(), of.end(), [](const Thing& a, const Thing& b) { return a.end < b.end; });
    const auto from = bars_.around(first->start), to = bars_.around(std::max(first->start, last->end - 10 * host::kSamePlace));    // one that ends where a bar begins is not in that bar
    if (!from || !to) return std::nullopt;
    return std::pair{ from->number, to->number };
}

} // namespace cunductor::requests
