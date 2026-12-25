#include "came_back.h"

namespace cunductor::host {

void CameBack::add(uint64_t was, uint64_t now)
{
    const uint64_t known = first(was);
    if (!known || !now || known == now || first_.contains(now)) return;
    first_[now] = known;
    later_[known].push_back(now);
}

uint64_t CameBack::first(uint64_t number) const
{
    const auto it = first_.find(number);
    return it == first_.end() ? number : it->second;
}

void CameBack::clear()
{
    first_.clear();
    later_.clear();
}

} // namespace cunductor::host
