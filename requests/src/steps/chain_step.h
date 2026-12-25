// What the steps on the slots, sends and outputs of a mixer channel have in common: when they write, and when they look.
#pragma once
#include "cunductor/chain.h"
#include "cunductor/step.h"
#include "thing.h"

namespace cunductor::requests {

class ChainStep : public edit::Step {
public:
    explicit ChainStep(edit::Description what) : what_(std::move(what)) {}

    edit::Description describe() const override { return what_; }
    edit::Limits limits() const override { return { 100, 10 * 60 * 1000 }; }    // a heavy instrument takes its time

    edit::Progress write() final { return begin(false); }
    edit::Progress putBack() final { return begin(true); }
    edit::Progress resume() final;
    std::optional<edit::Reading> readBack() final { return noted() ? read(false) : std::nullopt; }
    std::optional<edit::Reading> readPutBack() final { return noted() ? read(true) : std::nullopt; }

protected:
    // One turn of the writing; Working = the next one goes on. `turn` counts them from 0.
    virtual edit::Progress go(bool back, int turn) = 0;
    virtual std::optional<edit::Reading> read(bool back) = 0;
    virtual Words saying(bool) const { return {}; }       // what he reads while Cubase does not answer
    virtual Words inTheWay(bool) const { return {}; }         // it cannot be now: known before it is announced

    bool noted();           // Cubase has noted the change before in the MixConsole History

    edit::Description what_;

private:
    edit::Progress begin(bool back);

    bool back_ = false;
    int turn_ = 0, asked_ = 0;
};

uint64_t channelNow(Thing& track);          // 0 = none, or the track is not there yet
edit::Progress progressOf(const host::ChainWritten& w);
// What check() makes of a try: something open in Cubase is over by the time, or is waited for.
edit::Check checkOf(const host::ChainWritten& tried);

// Of a step on `track` that also needs a group or FX track, `other`: NULL, or one this task makes.
std::vector<size_t> needsOf(const Thing& track, const Thing* other);

// Why a step that loads, removes or routes cannot be made here at all; "" = it can.
std::string cannotChain();

} // namespace cunductor::requests
