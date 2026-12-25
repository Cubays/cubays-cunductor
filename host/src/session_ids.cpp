#include "cunductor/session_ids.h"

#include <cstdio>

namespace cunductor::host {

std::string SessionIds::idFor(uint64_t handle)
{
    if (!handle) return {};
    auto [it, isNew] = numbers_.try_emplace(handle, last_ + 1);
    if (isNew) ++last_;
    char buf[32];
    snprintf(buf, sizeof buf, "%c-%08x-%u", prefix_, tag_, it->second);
    if (isNew) handles_[buf] = handle;
    return buf;
}

uint64_t SessionIds::find(std::string_view id) const
{
    auto it = handles_.find(std::string(id));
    return it == handles_.end() ? 0 : it->second;
}

bool SessionIds::isOld(std::string_view id) const
{
    unsigned tag = 0, number = 0;
    char prefix = 0;
    return sscanf(std::string(id).c_str(), "%c-%8x-%u", &prefix, &tag, &number) == 3 && prefix == prefix_ && tag != tag_;
}

void SessionIds::newSession(uint32_t tag)
{
    tag_ = tag == tag_ ? tag + 1 : tag;
    last_ = 0;
    numbers_.clear();
    handles_.clear();
}

} // namespace cunductor::host
