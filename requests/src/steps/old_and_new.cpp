#include "old_and_new.h"

#include "cunductor/host.h"
#include "cunductor/texts.h"
#include "in_place.h"
#include "remake.h"

namespace cunductor::requests {
namespace {

Words wordFor(const Thing& thing) { return thing.kind == Thing::Kind::Track ? say("the track") : thing.kind == Thing::Kind::Event ? say("the audio") : say("the part"); }

// Cubays reads the names and the order of the tracks a moment after the edit, so a "no" is asked again for two seconds.
class ReadUntil {
public:
    std::optional<edit::Reading> operator()(bool asWanted)
    {
        if (!asWanted && --left_ > 0) return std::nullopt;
        left_ = kAsks;
        return edit::Reading{ asWanted ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt, {} };
    }

private:
    static constexpr int kAsks = 40;        // 50 ms apart
    int left_ = kAsks;
};

class ValueStep final : public edit::Step {
public:
    ValueStep(OldAndNew value, std::shared_ptr<SongEdit> edit) : v_(std::move(value)), edit_(std::move(edit)), remakes_(v_.thing->remakes.size()) {}

    edit::Description describe() const override { return v_.shown; }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }
    Words onlyByUndo() override { return v_.comesBack ? Words() : edit::undoBringsItBack(); }

    edit::Check check() override
    {
        if (const edit::Check c = ready(*v_.thing, *edit_, v_.locked); c.verdict != edit::Check::Verdict::Go) return c;
        return now() == Now::Other ? changed(v_.other) : goes();
    }
    edit::Progress write() override { return set(true); }
    std::optional<edit::Reading> readBack() override
    {
        std::optional<edit::Reading> r = readBack_(there() == true);
        if (r && r->result != edit::Result::Applied && atHand(*v_.thing))
            if (const Words now = v_.shows(); !now.empty()) r->reached = edit::Value{ now, {} };
        return r;
    }
    void undone() override { in_.undone(); }
    std::optional<bool> there() override
    {
        if (!atHand(*v_.thing)) return in_.still();
        const Now now = this->now();
        return in_.see(now == Now::Other ? std::nullopt : std::optional(now == Now::New));
    }
    edit::Check checkPutBack(bool over) override
    {
        if (there() == false) return nothingThere();
        if (!atHand(*v_.thing)) return refuses(whyNotAtHand(*v_.thing, wordFor(*v_.thing)));
        if (const Words why = v_.inTheWay ? v_.inTheWay() : Words(); !why.empty()) return refuses(why);
        if (now() != Now::Other) return goes();
        return withHis(over ? goes() : refuses(v_.other, edit::Refusal::HasChanged), { v_.shows(), {} });
    }
    edit::Progress putBack() override
    {
        again_ = false;
        return set(false);
    }
    bool settled() override { return v_.setAgain && atHand(*v_.thing) && v_.setAgain(); }
    Words notBack() override
    {
        const Words missing = v_.missing && atHand(*v_.thing) ? v_.missing() : Words();
        return missing.empty() ? missing : say("{0} did not come back", missing);
    }
    void putBackUndone(bool undone) override
    {
        in_.putBack(!undone);
        if (v_.known) v_.known(undone);
    }
    std::optional<edit::Reading> readPutBack() override
    {
        const bool back = there() == false;
        if (back && v_.setAgain && !std::exchange(again_, true) && v_.setAgain()) return std::nullopt;      // read a moment later
        std::optional<edit::Reading> r = readPutBack_(back);
        if (r && back)
            if (Words left = notBack(); !left.empty()) r->detail = std::move(left);
        return r;
    }

private:
    using Now = OldAndNew::Now;

    // A part this task splits or glues: before that it is still the whole one, and once a later step has done it, that one says it all.
    Now now() const
    {
        const auto& all = v_.thing->remakes;
        if (remakes_ && !all[remakes_ - 1]->visit) return Now::Old;
        if (all.size() > remakes_ && all[remakes_]->visit) return all[remakes_]->look() ? Now::New : Now::Old;
        return v_.now();
    }
    edit::Progress set(bool wanted)
    {
        const host::Outcome o = v_.set(wanted);
        if (o.ok && wanted) in_.written();
        if (o.ok && v_.known) v_.known(wanted);
        return progressOf(o);
    }

    const OldAndNew v_;
    const std::shared_ptr<SongEdit> edit_;
    const size_t remakes_;                  // so many of the thing come before this step
    InPlace in_{ edit_ };
    ReadUntil readBack_, readPutBack_;
    bool again_ = false;                    // setAgain() was asked for this put back
};

class Deletion final : public edit::Step {
public:
    Deletion(Deleted deleted, std::shared_ptr<SongEdit> edit) : d_(std::move(deleted)), edit_(std::move(edit)) {}

    edit::Description describe() const override { return d_.shown; }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }
    Words onlyByUndo() override { return d_.write ? d_.onlyByUndo() : edit::undoBringsItBack(); }

    edit::Check check() override { return ready(*d_.thing, *edit_); }
    edit::Progress write() override
    {
        if (d_.note) d_.note();
        const host::Outcome o = d_.remove();
        if (o.ok && d_.thing->rowsMoved) *d_.thing->rowsMoved = true;
        return progressOf(o);
    }
    std::optional<edit::Reading> readBack() override { return readBack_(d_.gone() == true); }
    void undone() override { there_ = false; }
    bool settled() override { return d_.setAgain && d_.thing->visit == host::visit() && d_.setAgain(); }
    Words notBack() override
    {
        const Words missing = d_.missing && d_.thing->visit == host::visit() ? d_.missing() : Words();
        return missing.empty() ? missing : say("{0} did not come back", missing);
    }
    // Is it deleted still? After the project was away its id says nothing any more.
    std::optional<bool> there() override
    {
        if (d_.thing->visit != host::visit()) return there_;
        if (const std::optional<bool> gone = d_.gone()) there_ = gone;
        return there_;
    }
    edit::Check checkPutBack(bool) override
    {
        copy_ = false;
        if (there() == false) return nothingThere();
        return d_.thing->visit == host::visit() ? goes() : refuses(say("{0} cannot be brought back since another project was active", wordFor(*d_.thing)));
    }
    edit::Progress putBack() override
    {
        const host::Outcome o = d_.write();
        copy_ = o.ok;
        return progressOf(o);
    }
    std::optional<edit::Reading> readPutBack() override
    {
        std::optional<edit::Reading> r = readPutBack_(d_.gone() == false);
        if (r && copy_) {
            r->detail = notBack();
            if (r->detail.empty()) r->detail = say("it came back as a copy");
        }
        return r;
    }

private:
    const Deleted d_;
    const std::shared_ptr<SongEdit> edit_;
    std::optional<bool> there_ = true;      // the deletion, as last seen
    bool copy_ = false;                     // the put back that is being read has written one
    ReadUntil readBack_, readPutBack_;
};

} // namespace

std::unique_ptr<edit::Step> oldAndNew(OldAndNew value, std::shared_ptr<SongEdit> edit) { return std::make_unique<ValueStep>(std::move(value), std::move(edit)); }

std::unique_ptr<edit::Step> deletion(Deleted deleted, std::shared_ptr<SongEdit> edit) { return std::make_unique<Deletion>(std::move(deleted), std::move(edit)); }

} // namespace cunductor::requests
