#include "playback.h"

#include <cmath>

#include "cunductor/host.h"
#include "cunductor/song_jobs.h"

namespace cunductor::requests {
namespace {

constexpr int kTick = 30;           // ms between two looks
constexpr int kSettle = 150;        // after a stop or a switch of the cycle the cursor is not yet where it will be
constexpr int kPatience = 2000;     // for Cubase to begin or to stop

bool same(double a, double b) { return std::fabs(a - b) < host::kSamePlace; }

} // namespace

std::string Playback::play(const Play& what)
{
    const std::optional<host::Transport> now = host::readTransport();
    if (!now) return "unavailable";
    if (now->recording) return "recording";
    if (host::songWorks()) return "busy";
    if (visit_ != host::visit()) forget();
    visit_ = host::visit();
    failed_.clear();
    stopAsked_ = false;
    wasPlaying_ = now->playing && !range_;

    if (what.to) {
        const bool ourLocators = range_ && range_->cycle && same(now->left, *range_->from) && same(now->right, *range_->to);
        if (!his_)
            his_ = His{ now->cycle, now->left, now->right, now->ppq };
        else {
            // Of the range before: what he has changed is what he has now.
            if (!ourLocators) his_->left = now->left, his_->right = now->right;
            if (!range_ || now->cycle != range_->cycle) his_->cycle = now->cycle;
            if (ourLocators && !what.cycle) host::setLocators(his_->left, his_->right);
        }
        range_ = what;
        if (what.cycle) host::setLocators(*what.from, *what.to);
        host::setCycle(what.cycle);         // once: his cycle would hold it in
    } else if (range_) {
        // Somewhere else now: the range is over, and the cursor is not to go back.
        giveBackSettings(*now);
        his_.reset();
    } else
        his_.reset();
    from_ = what.from;
    setOnly_ = false;
    next(Phase::Setting, what.to ? kSettle : 0);
    tick();
    return {};
}

std::string Playback::stop()
{
    const std::optional<host::Transport> now = host::readTransport();
    if (!now) return "unavailable";
    if (now->recording) return "recording";
    if (host::songWorks()) return "busy";
    if (visit_ != host::visit()) forget();
    visit_ = host::visit();
    failed_.clear();
    stopAsked_ = true;
    wasPlaying_ = now->playing;
    if (now->playing) {
        const host::Outcome o = host::stopPlaying();
        if (!o.ok) return "busy";
    } else if (phase_ == Phase::Idle && !range_)
        return {};
    stoppedAt_ = 0;
    until_ = out_.now() + kPatience;
    phase_ = Phase::Stopping;
    out_.callMeIn(kTick);
    return {};
}

std::string Playback::set(const Setting& what, host::Transport& before)
{
    std::optional<host::Transport> now = host::readTransport();
    if (!now) return "unavailable";
    if (now->recording) return "recording";
    if (host::songWorks()) return "busy";
    if (visit_ != host::visit()) forget();
    visit_ = host::visit();
    failed_.clear();
    stopAsked_ = false;
    wasPlaying_ = now->playing;
    // A range of ours is over, he has his own again, and that is what is changed.
    const bool ranged = range_.has_value();
    giveBackSettings(*now);
    now = host::readTransport();
    if (!now) return "unavailable";
    before = *now;
    if (his_) before.ppq = his_->cursor;
    his_.reset();

    if (what.left) host::setLocators(*what.left, what.right.value_or(before.right));
    if (what.cycle) host::setCycle(*what.cycle);
    from_ = what.cursor;
    setOnly_ = true;
    next(Phase::Setting, what.cycle || ranged ? kSettle : 0);
    tick();
    return {};
}

bool Playback::settled() const
{
    return phase_ == Phase::Idle || (phase_ == Phase::Running && !stopAsked_);
}

void Playback::tick()
{
    if (phase_ == Phase::Idle) return;
    if (visit_ != host::visit()) return forget();     // another project: nothing of his there is ours
    const std::optional<host::Transport> now = host::readTransport();
    if (now && now->recording) return forget();
    if (!now || host::songWorks()) return out_.callMeIn(kSettle);

    const int64_t at = out_.now();
    switch (phase_) {
    case Phase::Idle: break;
    case Phase::Setting:
        if (at < until_) return out_.callMeIn(kTick);
        return start(*now);
    case Phase::Starting:
        if (now->playing) {
            if (!range_) { phase_ = Phase::Idle; return; }   // nothing to give back later
            phase_ = Phase::Running;
            lastAt_ = at;
            lastSeconds_ = now->seconds;
        } else if (at >= until_) {
            failed_ = "not_started";
            stoppedAt_ = 0;
            next(Phase::Stopping, kTick);
            return;
        }
        return out_.callMeIn(kTick);
    case Phase::Running: return run(*now);
    case Phase::Stopping:
        if (now->playing) {
            if (at >= until_) { failed_ = "not_stopped"; return forget(); }
            return out_.callMeIn(kTick);
        }
        if (!stoppedAt_) stoppedAt_ = at;
        if (at - stoppedAt_ < kSettle) return out_.callMeIn(kTick);
        giveBackSettings(*now);
        if (!his_) { phase_ = Phase::Idle; return; }
        return next(Phase::Restoring, kSettle);
    case Phase::Restoring:
        if (at < until_) return out_.callMeIn(kTick);
        if (!now->playing) host::locate(his_->cursor);
        his_.reset();
        phase_ = Phase::Idle;
        return;
    }
}

void Playback::start(const host::Transport& now)
{
    host::Outcome o{ true, {} };
    if (from_) o = host::locate(*from_);
    if (setOnly_) {
        phase_ = Phase::Idle;
        if (!o.ok) failed_ = "not_set";
        return;
    }
    if (o.ok && !now.playing) o = host::startPlaying();
    if (!o.ok) {
        failed_ = "not_started";
        stoppedAt_ = 0;
        until_ = out_.now() + kPatience;
        phase_ = Phase::Stopping;
        return out_.callMeIn(kTick);
    }
    until_ = out_.now() + kPatience;
    phase_ = Phase::Starting;
    out_.callMeIn(kTick);
}

// A range of ours plays.
void Playback::run(const host::Transport& now)
{
    if (!now.playing) {
        stoppedAt_ = 0;
        until_ = out_.now() + kPatience;
        phase_ = Phase::Stopping;
        return tick();
    }
    const int64_t at = out_.now();
    const double passed = (at - lastAt_) / 1000.0;
    const bool jumped = range_->cycle ? now.ppq < *range_->from - 1 || now.ppq > *range_->to + 1
                                      : now.seconds < lastSeconds_ - 0.05 || now.seconds > lastSeconds_ + passed + 1;
    lastAt_ = at;
    lastSeconds_ = now.seconds;
    if (jumped) {
        // He has taken over: what plays on is his.
        giveBackSettings(now);
        his_.reset();
        phase_ = Phase::Idle;
        return;
    }
    if (!range_->cycle && now.ppq >= *range_->to - host::kSamePlace) {
        host::stopPlaying();
        stoppedAt_ = 0;
        until_ = at + kPatience;
        phase_ = Phase::Stopping;
    }
    out_.callMeIn(kTick);
}

// Only what is still as we set it.
void Playback::giveBackSettings(const host::Transport& now)
{
    if (!range_ || !his_) return;
    if (range_->cycle && same(now.left, *range_->from) && same(now.right, *range_->to)) host::setLocators(his_->left, his_->right);
    if (now.cycle == range_->cycle) host::setCycle(his_->cycle);
    range_.reset();
}

void Playback::forget()
{
    phase_ = Phase::Idle;
    range_.reset();
    his_.reset();
}

void Playback::next(Phase phase, int ms)
{
    phase_ = phase;
    until_ = out_.now() + ms;
    out_.callMeIn(ms ? ms : kTick);
}

} // namespace cunductor::requests
