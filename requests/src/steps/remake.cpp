#include "remake.h"

#include "cunductor/audio_event.h"
#include "cunductor/host.h"

namespace cunductor::requests {

void Remake::begin(const std::vector<ThingRef>& from)
{
    was.clear();
    for (const ThingRef& t : from) was.push_back(t->handle);
    visit = host::visit();
}

std::vector<uint64_t> Remake::back() const
{
    std::vector<uint64_t> all;
    if (visit == host::visit())
        for (const uint64_t id : was)
            if (host::readPart(id) || host::readEvent(id)) all.push_back(id);
    return all;
}

} // namespace cunductor::requests
