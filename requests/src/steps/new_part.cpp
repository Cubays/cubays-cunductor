#include "new_part.h"

#include <algorithm>
#include <cmath>

#include "cunductor/texts.h"
#include "cunductor/host.h"
#include "cunductor/unseen.h"
#include "how_played.h"
#include "list.h"

namespace cunductor::requests {
namespace {

bool samePlace(double a, double b) { return std::fabs(a - b) < host::kSamePlace; }

class NewPartsStep final : public edit::Step {
public:
    NewPartsStep(NewParts what, std::shared_ptr<SongEdit> edit) : what_(std::move(what)), track_(*what_.parts[0]->track), edit_(std::move(edit)) {}

    edit::Description describe() const override { return what_.shown; }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }
    bool writesAgain() const override { return true; }

    edit::Check check() override
    {
        if (const Words why = edit_->cannot(); !why.empty()) return refuses(why);
        if (const Words other = otherBars(what_.bars); !other.empty()) return changed(other);
        if (what_.source)
            if (const edit::Check c = ready(*what_.source, *edit_, true); c.verdict != edit::Check::Verdict::Go) return c;
        if (!track_.handle) return later();
        if (const Words other = otherTrack(track_); !other.empty()) return changed(other);
        return host::holdsParts(track_.handle) == host::Holds::Parts ? goes() : refuses(say("{0} is not in the project any more", say("the track")));
    }
    edit::Progress write() override
    {
        for (const ThingRef& p : what_.parts) {
            const host::Outcome o = what_.make(*p);
            p->visit = host::visit();
            if (!o.ok) return progressOf(o);
            std::erase_if(track_.parts, [&](const std::weak_ptr<Thing>& was) { return was.lock() == p; });      // of a write before
            track_.parts.push_back(p);
        }
        return { edit::Progress::Status::Done, {} };
    }
    std::optional<edit::Reading> readBack() override
    {
        const bool one = what_.parts.size() == 1;
        for (const ThingRef& part : what_.parts) {
            const std::optional<host::Part> p = host::readPart(part->handle);
            if (!p) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, one ? say("the new part is not in the project") : say("one of the new parts is not in the project") };
            if (!asLeft(*part, *p)) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("the new part is not where it was meant to be") };
        }
        if (what_.source) left_ = prints();
        return edit::Reading{ edit::Result::Applied, std::nullopt, {} };
    }

    void undone() override { there_ = false; }
    std::optional<bool> there() override
    {
        bool any = false;
        for (const ThingRef& p : what_.parts) {
            if (!atHand(*p)) return there_;
            any |= host::readPart(p->handle).has_value();
        }
        return there_ = any;
    }

    edit::Check checkPutBack(bool over) override
    {
        if (there() == false) return nothingThere();
        going_.clear();
        told_ = true;
        Since since;
        for (const ThingRef& part : what_.parts) {
            if (!atHand(*part)) return refuses(whyNotAtHand(*part, say("the part")));
            const std::optional<host::Part> p = host::readPart(part->handle);
            if (!p && what_.parts.size() > 1) continue;         // he has deleted this one
            if (const edit::Check c = canGo(*part, p, since); c.verdict != edit::Check::Verdict::Go) return c;
            going_.push_back(part->handle);
        }
        told_ |= over;
        return since.check(over);
    }
    Words onlyByUndo() override
    {
        return !what_.source || told_ ? Words() : say("it cannot be read whether what is in the part was changed since");
    }
    edit::Progress putBack() override
    {
        for (uint64_t part : going_)
            if (const host::Outcome o = host::deletePart(part); !o.ok) return progressOf(o);
        return { edit::Progress::Status::Done, {} };
    }
    std::optional<edit::Reading> readPutBack() override
    {
        return edit::Reading{ there() == false ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt, {} };
    }

private:
    using Prints = std::map<const Thing*, std::optional<uint64_t>>;
    Prints prints() const
    {
        Prints all;
        for (const ThingRef& part : what_.parts) all[part.get()] = host::printOfPart(part->handle);
        return all;
    }
    edit::Check canGo(Thing& part, const std::optional<host::Part>& p, Since& since)
    {
        if (!p) return refuses(notFoundAgain(say("the part")));
        if (p->locked) return refuses(say("{0} is locked in Cubase", say("the part")));
        if (!asLeft(part, *p)) since.was(say("the part was moved, resized or renamed"));
        const host::Copies copies = host::copiesOf(part.handle);
        if (what_.shared && copies.shared == host::Answer::Yes && copies.places > (int)what_.parts.size()) return goes();      // the others keep all that is in it
        switch (copies.shared) {
        case host::Answer::No: break;
        case host::Answer::Yes: since.was(say("the part has shared copies now")); break;
        case host::Answer::Unknown: since.cannotTell(say("it cannot be read whether the part has shared copies now")); break;
        }
        // Much came with a copy that is not from this task: all of it is as it was, or it is his now.
        if (what_.source) {
            const auto left = left_.find(&part);
            const std::optional<uint64_t> now = host::printOfPart(part.handle);
            if (left != left_.end() && left->second && now && *now != *left->second) since.was(say("what is in the part was changed"));
            told_ &= left != left_.end() && left->second && now;
            return goes();
        }
        for (const host::Note& n : host::notesOf(part.handle))
            if (!part.ours.count(n.id)) since.was(say("there are notes in the part that are not from this task"));
        if (part.wroteControllers && !controllersAsLeft(part)) since.was(say("the controllers of the part were changed"));
        // Cubase says that there is more in it: what this task wrote itself, as long as that is as it was.
        if (part.wroteExpression) {
            if (!playedAsLeft(part)) since.was(say("the note expression or the articulations of the part were changed"));
            if (!part.wroteControllers && !host::controllersOf(part.handle).empty()) since.was(say("the controllers of the part were changed"));
            return goes();
        }
        switch (more(part)) {
        case host::Answer::No: break;
        case host::Answer::Yes: since.was(say("there is more in the part than notes now, for example controllers")); break;
        case host::Answer::Unknown: since.cannotTell(say("it cannot be read whether there is more in the part than notes now, for example controllers")); break;
        }
        return goes();
    }
    // More than notes and the controllers this task has written.
    static host::Answer more(const Thing& part) { return part.wroteControllers ? host::partHoldsHidden(part.handle) : host::partHoldsMore(part.handle); }
    bool asLeft(const Thing& part, const host::Part& p) const
    {
        return p.track == track_.handle && samePlace(p.start, part.start) && samePlace(p.end, part.end) && host::isCalled(p, part.name);
    }

    const NewParts what_;
    Thing& track_;
    const std::shared_ptr<SongEdit> edit_;
    Prints left_;                           // of copies: host::printOfPart as this task has left them
    bool told_ = true;                      // ... and then and now it could be read
    std::vector<uint64_t> going_;
    std::optional<bool> there_;             // as last seen
};

} // namespace

std::unique_ptr<edit::Step> newParts(NewParts what, std::shared_ptr<SongEdit> edit) { return std::make_unique<NewPartsStep>(std::move(what), std::move(edit)); }

ThingRef plannedPart(const ThingRef& track, std::string name, double start, double end, TaskDraft& draft)
{
    auto part = std::make_shared<Thing>();
    part->kind = Thing::Kind::Part;
    part->made = true;
    part->step = draft.step;
    part->name = part->label = std::move(name);
    part->track = track;
    part->start = start;
    part->end = end;
    track->planned.push_back({ start, end, part->name, part });
    return part;
}

Words onTopOf(Thing& track, double start, double end, const Thing* self, TaskDraft& draft)
{
    std::string under;
    const auto look = [&](double from, double to, const std::string& called) {
        if (under.empty() && from < end - host::kSamePlace && to > start + host::kSamePlace) under = called;
    };
    for (const Thing::Range& r : track.planned) {
        const ThingRef part = r.part.lock();
        if (part && (part.get() == self || part->over)) continue;
        if (part && part->plan) look(part->plan->start, part->plan->end, r.name);
        else look(r.start, r.end, r.name);
    }
    for (uint64_t id : track.handle ? host::partsOf(track.handle) : std::vector<uint64_t>()) {
        const auto p = host::readPart(id);
        if (!p || draft.deletedParts.count(id) || draft.hidden.count(id) || (self && (self->handle == id || self->id == id))) continue;
        const ThingRef& known = draft.existing(Thing::Kind::Part, id);      // an earlier step may move it
        if (known && known->plan) look(known->plan->start, known->plan->end, p->name);
        else look(p->start, p->end, p->name);
    }
    return under.empty() ? Words() : say("It lies on top of the part \"{0}\".", under);
}

} // namespace cunductor::requests
