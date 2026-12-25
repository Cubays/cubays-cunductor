#include "cunductor/side_chain.h"

#include <algorithm>

#include "cunductor/own_change.h"
#include "cunductor/texts.h"
#include "chain_api.h"
#include "internal.h"
#include "plugins_api.h"

namespace cunductor::host {

std::string sideChainMissing()
{
    if (!C) return chainMissing();
    const bool there = CU_SVC_HAS_FN(CuChainApi, C, sideChain) && CU_SVC_HAS_FN(CuChainApi, C, sideChainSources) && CU_SVC_HAS_FN(CuChainApi, C, setSideChain);
    return there ? "" : "this Cubays core cannot reach side-chains";
}

std::optional<SideChain> readSideChain(uint64_t channel, int slot)
{
    int32_t on = -1;
    const int n = channel && sideChainMissing().empty() ? C->sideChain(channel, slot, nullptr, 0, &on) : 0;
    if (n <= 0 || on < 0) return std::nullopt;
    std::vector<CuChainDest> all((size_t)n);
    all.resize((size_t)std::clamp(C->sideChain(channel, slot, all.data(), n, nullptr), 0, n));
    SideChain s{ on != 0, {} };
    for (const CuChainDest& d : all) s.inputs.push_back(destinationFrom(d));
    return s;
}

std::vector<SideChainSource> sideChainSources(uint64_t channel, int slot)
{
    const int n = channel && sideChainMissing().empty() ? C->sideChainSources(channel, slot, nullptr, 0) : 0;
    if (n <= 0) return {};
    std::vector<CuChainSource> all((size_t)n);
    all.resize((size_t)std::clamp(C->sideChainSources(channel, slot, all.data(), n), 0, n));
    std::vector<SideChainSource> out;
    for (const CuChainSource& s : all) out.push_back({ s.channel, s.number, s.input, s.on != 0 });
    return out;
}

ChainWritten switchSideChain(uint64_t channel, int slot, uint64_t device, bool on, bool tryOnly)
{
    if (const std::string why = sideChainMissing(); !why.empty()) return { ChainWritten::How::Refused, why };
    std::optional<OwnChange> change;
    if (!tryOnly) change.emplace(Own{ .what = Own::What::Slot, .channel = channel, .device = device });
    const int status = C->setSideChain(H, channel, slot, plugins::standing(device), on, tryOnly ? CU_CHAIN_CHECK_ONLY : 0, nullptr);
    if (status == CU_CHAIN_NOT_ALLOWED) return { ChainWritten::How::Refused, say("the plug-in has no side-chain") };
    return chainWritten(status);
}

} // namespace cunductor::host
