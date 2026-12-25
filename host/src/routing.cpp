#include "cunductor/routing.h"

#include <algorithm>

#include "cunductor/own_change.h"
#include "chain_api.h"
#include "cunductor/mixer.h"
#include "cunductor/modulation.h"
#include "cunductor/track_names.h"
#include "internal.h"

namespace cunductor::host {
Destination destinationFrom(const CuChainDest& d)
{
    using K = Destination::Kind;
    const K kind = d.kind == CU_CHAIN_DEST_NONE ? K::None : d.kind == CU_CHAIN_DEST_OUTPUT ? K::Output : d.kind == CU_CHAIN_DEST_GROUP ? K::Group
                 : d.kind == CU_CHAIN_DEST_FX ? K::Fx : d.kind == CU_CHAIN_DEST_SIDECHAIN ? K::SideChain : K::Other;
    return { kind, d.nameUtf8, d.channel, d.bus };
}

namespace {

CuChainDest destOf(const Destination& d)
{
    using K = Destination::Kind;
    CuChainDest out{};
    out.kind = d.kind == K::None ? CU_CHAIN_DEST_NONE : d.kind == K::Output ? CU_CHAIN_DEST_OUTPUT : d.kind == K::Group ? CU_CHAIN_DEST_GROUP
             : d.kind == K::Fx ? CU_CHAIN_DEST_FX : d.kind == K::SideChain ? CU_CHAIN_DEST_SIDECHAIN : CU_CHAIN_DEST_OTHER;
    out.bus = d.bus;
    out.channel = d.channel;
    d.name.copy(out.nameUtf8, sizeof out.nameUtf8 - 1);
    return out;
}

} // namespace

// A side-chain and "No Bus" have no channel; a renamed group keeps its own. The side-chain of a plug-in that was loaded again has
// another bus.
bool sameDestination(const Destination& a, const Destination& b)
{
    if (a.kind != b.kind) return false;
    return a.channel && b.channel ? a.channel == b.channel : a.name == b.name && (a.kind == Destination::Kind::SideChain || !a.bus || !b.bus || a.bus == b.bus);
}

int sendCount(uint64_t channel) { return C && channel ? std::max(C->sendCount(channel), 0) : 0; }

std::optional<Send> readSend(uint64_t channel, int number)
{
    CuChainSend s{ sizeof s };
    if (!C || !channel || C->send(channel, number, &s) != CU_CHAIN_OK) return std::nullopt;
    std::string text = s.levelUtf8;
    if (const std::optional<double> own = s.destination.kind == CU_CHAIN_DEST_NONE ? std::nullopt : ownSetting({ ModulatedValue::Kind::SendLevel, channel, (uint32_t)number })) s.levelDb = *own, text = mixText(someOutput(), MixValue::Volume, *own);
    else if (text.find_first_of("0123456789") != std::string::npos) text += " dB";
    return Send{ s.on != 0, s.pre != 0, s.levelDb, s.maxDb, std::move(text), destinationFrom(s.destination) };
}

std::optional<Destination> outputOf(uint64_t channel)
{
    CuChainDest d{};
    if (!C || !channel || C->output(channel, &d) != CU_CHAIN_OK) return std::nullopt;
    return destinationFrom(d);
}

std::vector<Destination> destinations(uint64_t channel, int number)
{
    const int n = C && channel ? C->destinations(channel, number, nullptr, 0) : 0;
    if (n <= 0) return {};
    std::vector<CuChainDest> all((size_t)n);
    all.resize((size_t)std::clamp(C->destinations(channel, number, all.data(), n), 0, n));
    std::vector<Destination> out;
    for (const CuChainDest& d : all) out.push_back(destinationFrom(d));
    return out;
}

std::vector<Into> goingInto(uint64_t channel)
{
    std::vector<Into> all;
    if (!C || !channel) return all;
    for (const TrackNames::Row& row : readTrackNames().rows) {
        const uint64_t from = channelOf(row.track);
        if (!from || from == channel) continue;
        if (const std::optional<Destination> d = outputOf(from); d && d->channel == channel) all.push_back({ row.track, row.name, -1 });
        for (int i = 0, n = sendCount(from); i < n; ++i)
            if (const std::optional<Send> s = readSend(from, i); s && s->to.channel == channel) all.push_back({ row.track, row.name, i });
    }
    return all;
}

ChainWritten writeSend(uint64_t channel, int number, const SendChange& want, bool tryOnly)
{
    if (!C) return { ChainWritten::How::Refused, chainMissing() };
    CuChainSendEdit e{ sizeof e };
    const CuChainDest to = want.to ? destOf(*want.to) : CuChainDest{};
    e.which = (want.to ? CU_CHAIN_DESTINATION : 0u) | (want.level ? CU_CHAIN_LEVEL : 0u) | (want.pre ? CU_CHAIN_PRE : 0u) | (want.on ? CU_CHAIN_ON : 0u);
    e.destination = want.to ? &to : nullptr;
    e.levelDb = want.level.value_or(0);
    e.pre = want.pre.value_or(false);
    e.on = want.on.value_or(false);
    e.flags = tryOnly ? CU_CHAIN_CHECK_ONLY : 0;
    std::optional<OwnChange> change;
    if (!tryOnly) change.emplace(Own{ .what = Own::What::Route, .channel = channel });
    return chainWritten(C->setSend(H, channel, number, &e, nullptr));
}

ChainWritten writeOutput(uint64_t channel, const Destination& to, bool tryOnly)
{
    if (!C) return { ChainWritten::How::Refused, chainMissing() };
    std::optional<OwnChange> change;
    if (!tryOnly) change.emplace(Own{ .what = Own::What::Route, .channel = channel });
    const CuChainDest d = destOf(to);
    return chainWritten(C->setOutput(H, channel, &d, tryOnly ? CU_CHAIN_CHECK_ONLY : 0, nullptr));
}

} // namespace cunductor::host
