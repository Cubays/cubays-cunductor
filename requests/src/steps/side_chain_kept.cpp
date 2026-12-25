#include "side_chain_kept.h"

#include "cunductor/counted.h"
#include "cunductor/mixer.h"
#include "cunductor/texts.h"

namespace cunductor::requests {
namespace {

using How = host::ChainWritten::How;

host::ChainWritten turn(uint64_t channel, int slot, bool on)
{
    const std::optional<host::Slot> now = host::readSlot(channel, slot);
    return now && now->device ? host::switchSideChain(channel, slot, now->device, on) : host::ChainWritten{};
}

} // namespace

void KeptSideChain::keep(uint64_t channel, int slot)
{
    *this = {};
    const std::optional<host::SideChain> now = host::readSideChain(channel, slot);
    if (!now) return;
    on_ = now->on;
    for (const host::SideChainSource& s : host::sideChainSources(channel, slot)) {
        const std::optional<host::Send> send = s.send < 0 ? std::nullopt : host::readSend(s.channel, s.send);
        sources_.push_back({ s, send.value_or(host::Send{}) });
    }
}

bool KeptSideChain::write(uint64_t channel, int slot)
{
    host::ChainWritten w;
    if (!next_) {
        w = turn(channel, slot, true);
        if (w.how == How::NotNow) return false;
        if (w.how != How::Done) return missed_ = say("its side-chain switch"), true;
    } else if (next_ <= sources_.size()) {
        const Source& s = sources_[next_ - 1];
        const std::optional<host::SideChain> now = host::readSideChain(channel, slot);
        if (now && s.of.input < (int)now->inputs.size() && s.of.send >= -1) {       // Cubays does not set a direct routing
            const host::Destination& to = now->inputs[(size_t)s.of.input];
            if (s.of.send < 0) {
                const std::optional<host::Destination> out = host::outputOf(s.of.channel);
                if (out && out->kind == host::Destination::Kind::None) w = host::writeOutput(s.of.channel, to);
            } else if (const std::optional<host::Send> send = host::readSend(s.of.channel, s.of.send); send && send->to.kind == host::Destination::Kind::None) {
                w = host::writeSend(s.of.channel, s.of.send, { to, s.was.level, s.was.on, s.was.pre });     // one he has used since stays his
            }
        }
        if (w.how == How::NotNow) return false;
        if (w.how != How::Done) missed_ = say("what is sent into its side-chain");
    } else if (turn(channel, slot, false).how == How::NotNow) {         // he had it switched off, with everything still pointing at it
        return false;
    }
    return ++next_ > sources_.size() + (on_ ? 0 : 1);
}

} // namespace cunductor::requests
