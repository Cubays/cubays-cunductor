#include "chain_step.h"

#include "cunductor/mixer.h"

namespace cunductor::requests {
namespace {

constexpr int kFirstTurns = 2;          // so the window shows what is done before Cubase stops answering
constexpr int kMostAsked = 120;         // about six seconds: Cubase notes a change after 0.3, and one of what a modulator moves after three

} // namespace

edit::Progress ChainStep::begin(bool back)
{
    back_ = back;
    turn_ = -kFirstTurns;
    asked_ = 0;
    if (Words why = inTheWay(back); !why.empty()) return { edit::Progress::Status::NotNow, std::move(why) };
    return { edit::Progress::Status::Working, saying(back) };
}

// A change of a slot and one of a value must not meet before Cubase has noted the first one in the MixConsole History.
bool ChainStep::noted() { return !host::mixPending() || ++asked_ > kMostAsked; }

edit::Progress ChainStep::resume()
{
    if (turn_ < 0) ++turn_;
    if (turn_ < 0 || (!turn_ && !noted())) return { edit::Progress::Status::Working, saying(back_) };
    const edit::Progress p = go(back_, turn_++);
    if (p.status != edit::Progress::Status::Working) asked_ = 0;
    return p;
}

uint64_t channelNow(Thing& track) { return atHand(track) ? host::channelOf(track.handle) : 0; }

edit::Progress progressOf(const host::ChainWritten& w)
{
    using H = host::ChainWritten::How;
    using S = edit::Progress::Status;
    return { w.how == H::NotNow ? S::NotNow : w.how == H::Refused ? S::Nothing : S::Done, w.why };
}

edit::Check checkOf(const host::ChainWritten& tried)
{
    return tried.how == host::ChainWritten::How::Refused ? refuses(tried.why) : goes();
}

std::vector<size_t> needsOf(const Thing& track, const Thing* other)
{
    std::vector<size_t> needs;
    if (track.made) needs.push_back(track.step);
    if (other && other->made) needs.push_back(other->step);
    return needs;
}

std::string cannotChain()
{
    const std::string why = host::chainMissing();
    return why.empty() ? why : "This cannot be done here: " + why + '.';
}

} // namespace cunductor::requests
