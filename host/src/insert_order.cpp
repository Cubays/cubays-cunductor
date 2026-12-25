#include "cunductor/insert_order.h"

#include "cunductor/own_change.h"
#include "chain_api.h"
#include "internal.h"
#include "plugins_api.h"

namespace cunductor::host {

std::string moveMissing()
{
    if (!C) return chainMissing();
    return CU_SVC_HAS_FN(CuChainApi, C, moveSlot) && CU_SVC_HAS_FN(CuChainApi, C, orderSlots) ? "" : "this Cubays core cannot move inserts";
}

std::vector<uint64_t> insertOrder(uint64_t channel)
{
    std::vector<uint64_t> order;
    for (int i = 0, n = insertSlots(channel); i < n; ++i) {
        const std::optional<Slot> s = readSlot(channel, i);
        order.push_back(s ? s->device : 0);
    }
    while (!order.empty() && !order.back()) order.pop_back();
    return order;
}

ChainWritten moveInsert(uint64_t channel, int from, int to, uint64_t device, bool tryOnly, int* crossed)
{
    if (const std::string why = moveMissing(); !why.empty()) return { ChainWritten::How::Refused, why };
    CuChainMoved moved{ sizeof moved };
    std::optional<OwnChange> change;
    if (!tryOnly) change.emplace(Own{ .what = Own::What::Slot, .channel = channel });
    const ChainWritten w = chainWritten(C->moveSlot(H, channel, from, to, plugins::standing(device), tryOnly ? CU_CHAIN_CHECK_ONLY : 0, &moved));
    if (crossed) *crossed = moved.crossedFader;
    return w;
}

ChainWritten orderInserts(uint64_t channel, const std::vector<uint64_t>& order, bool tryOnly)
{
    if (const std::string why = moveMissing(); !why.empty()) return { ChainWritten::How::Refused, why };
    std::optional<OwnChange> change;
    if (!tryOnly) change.emplace(Own{ .what = Own::What::Slot, .channel = channel });
    std::vector<CuDeviceId> now;
    for (const uint64_t device : order) now.push_back(plugins::standing(device));
    static const CuDeviceId kNone = 0;
    return chainWritten(C->orderSlots(H, channel, now.empty() ? &kNone : now.data(), (int32_t)now.size(), tryOnly ? CU_CHAIN_CHECK_ONLY : 0, nullptr));
}

} // namespace cunductor::host
