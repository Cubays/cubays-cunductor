#include "rounds.h"

#include <algorithm>
#include <utility>

namespace cunductor::requests {

bool Rounds::anyOpen() const
{
    return std::any_of(rounds_.begin(), rounds_.end(), [](const Round& r) { return r.open; });
}

Round* Rounds::openOf(uint32_t process)
{
    for (Round& r : rounds_)
        if (r.open && r.client.process == process) return &r;
    return nullptr;
}

const Round* Rounds::find(uint64_t id) const
{
    for (const Round& r : rounds_)
        if (r.id == id) return &r;
    return nullptr;
}

void Rounds::wentBack(uint64_t id, uint64_t with)
{
    for (Round& r : rounds_) {
        if (r.id != id) continue;
        r.wentWith = with == id ? 0 : with;
        if (!std::exchange(r.open, false)) continue;
        log_("round " + std::to_string(r.id) + ": over, it goes back");
        if (allowed_ && allowed_->client.process == r.client.process) allowed_->used = false;
    }
}

void Rounds::forget(uint64_t id)
{
    std::erase_if(rounds_, [id](const Round& r) { return r.id == id && !r.open; });
}

void Rounds::close(Round& r, const char* why)
{
    r.open = false;
    log_("round " + std::to_string(r.id) + ": over, " + why);
    if (allowed_ && allowed_->client.process == r.client.process) allowed_.reset();
}

void Rounds::setMode(Mode m)
{
    if (m == mode_) return;
    mode_ = m;
    asked_.reset();
    allowed_.reset();
    if (m == Mode::ReadOnly)
        for (Round& r : rounds_)
            if (r.open) close(r, "it is read only again");
    log_(m == Mode::ReadOnly ? "mode: read only" : "mode: go ahead");
}

void Rounds::allow(int64_t now)
{
    if (mode_ != Mode::ReadOnly || allowed_) return;
    allowed_ = Allowed{ asked_ ? asked_->client : Client{}, now };
    asked_.reset();
    log_("the user allows a round" + (allowed_->client.name.empty() ? std::string() : " of " + allowed_->client.name));
}

void Rounds::takeBack()
{
    if (!allowed_) return;
    if (Round* r = openOf(allowed_->client.process)) close(*r, "the user ended it");
    allowed_.reset();
}

bool Rounds::mayChange(uint32_t process) const
{
    return mode_ == Mode::GoAhead || (allowed_ && (!allowed_->client.process || allowed_->client.process == process));
}

bool Rounds::ask(const Client& c, const std::string& title, int64_t now)
{
    const bool news = !asked_ || asked_->client.process != c.process || now - asked_->atMs >= kAsksAgainMs;
    asked_ = Asked{ c, title, now };
    return news;
}

Round& Rounds::join(const Client& c, uint64_t project, const std::string& title, int64_t now, int64_t wallMs)
{
    if (allowed_) allowed_ = Allowed{ c, now, true };
    if (asked_ && asked_->client.process == c.process) asked_.reset();
    if (Round* r = openOf(c.process)) {
        r->heardMs = now;
        return *r;
    }
    rounds_.push_back({ ++last_, c, project, wallMs, title, {}, true, now });
    return rounds_.back();
}

Round* Rounds::finish(const Client& c, const std::string& summary, const std::string& title)
{
    if (asked_ && asked_->client.process == c.process) asked_.reset();
    Round* r = openOf(c.process);
    if (r) close(*r, "the client is done");
    else {
        // It closed by itself before the client could say so. One that has its summary is not meant.
        const auto last = std::find_if(rounds_.rbegin(), rounds_.rend(), [&](const Round& x) { return x.client.process == c.process; });
        if (last != rounds_.rend() && last->summary.empty()) r = &*last;
    }
    if (allowed_ && (!allowed_->client.process || allowed_->client.process == c.process)) allowed_.reset();
    if (!r) return nullptr;
    r->summary = summary;
    if (!title.empty()) r->title = title;
    return r;
}

void Rounds::heard(uint32_t process, int64_t now)
{
    if (Round* r = openOf(process)) r->heardMs = now;
    if (allowed_ && allowed_->client.process == process) allowed_->heardMs = now;
}

void Rounds::projectChanged(uint64_t active)
{
    if (!active) return;            // between two
    for (Round& r : rounds_)
        if (r.open && r.project != active) close(r, "another project is active");
    allowed_.reset();
    asked_.reset();
}

void Rounds::tick(int64_t now, const std::function<bool(uint32_t)>& alive, const std::function<bool(uint32_t)>& works)
{
    for (Round& r : rounds_) {
        if (!r.open) continue;
        if (works(r.client.process)) r.heardMs = now;
        else if (!alive(r.client.process)) close(r, "its client is gone");
        else if (now - r.heardMs >= kSilenceMs) close(r, "its client has been silent for long");
    }
    if (allowed_ && !allowed_->used) {
        if (now - allowed_->heardMs >= kFirstChangeMs || (allowed_->client.process && !alive(allowed_->client.process))) {
            log_("the permission was not used and is over");
            allowed_.reset();
        }
    }
    if (asked_ && (now - asked_->atMs >= kFirstChangeMs || !alive(asked_->client.process))) asked_.reset();
}

Permission Rounds::permission() const
{
    if (mode_ == Mode::GoAhead) return { Permission::State::GoAhead, {}, {} };
    if (allowed_) return { Permission::State::Allowed, allowed_->client.name, {} };
    if (asked_) return { Permission::State::Asked, asked_->client.name, asked_->what };
    return {};
}

} // namespace cunductor::requests
