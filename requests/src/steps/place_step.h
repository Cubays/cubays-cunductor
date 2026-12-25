// A step that adds, changes or deletes one thing with a place and a name on a track the project has once: a marker or a section of
// the Arranger track.
//
// K, what differs:
//   Item (start, end, name), std::vector<Item> all()
//   bool isSame(a, b)                    the same thing, whatever else he did to it
//   bool asLeft(a, b)                    ... and nothing about it is different
//   Outcome add(Item&), change(now, to), remove(now)                    in the open edit; add fills in what Cubase chooses
//   Words what(item), value(item)        "the marker 3", "Verse, bar 9"
#pragma once
#include <algorithm>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "cunductor/counted.h"
#include "cunductor/texts.h"
#include "in_place.h"
#include "list.h"

namespace cunductor::requests {

template <class K>
class PlaceStep : public edit::Step {
public:
    using Item = typename K::Item;

    // Without `before` it makes one, without `after` it deletes it.
    PlaceStep(std::optional<Item> before, std::optional<Item> after, edit::Description shown, std::shared_ptr<SongEdit> edit)
        : before_(std::move(before)), after_(std::move(after)), shown_(std::move(shown)), edit_(std::move(edit)) {}

    edit::Description describe() const override { return shown_; }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }
    // What it has made or changed, once it is written.
    std::shared_ptr<const std::optional<Item>> left() const { return left_; }

    edit::Check check() override
    {
        if (const Words why = edit_->cannot(); !why.empty()) return refuses(why);
        if (!before_) return goes();
        const std::optional<Item> now = find(*before_);
        if (!now) return changed(say("{0} is not in the project any more", K::what(*before_)));
        return K::asLeft(*now, *before_) ? goes() : changed(nowIs(*now));
    }
    edit::Progress write() override
    {
        others_ = K::all();
        if (before_) std::erase_if(others_, [&](const Item& i) { return K::asLeft(i, *before_); });
        const host::Outcome o = !before_ ? K::add(*after_) : after_ ? K::change(*find(*before_), *after_) : K::remove(*find(*before_));
        if (o.ok) *left_ = after_, in_.written();
        return progressOf(o);
    }
    std::optional<edit::Reading> readBack() override
    {
        const std::optional<Item> now = find(after_ ? *after_ : *before_);
        if (!after_) return edit::Reading{ now ? edit::Result::NotConfirmed : edit::Result::Applied, std::nullopt, {} };
        if (!now) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, {} };
        return edit::Reading{ K::asLeft(*now, *after_) ? edit::Result::Applied : edit::Result::DifferentValue, edit::Value{ K::value(*now), {} }, {} };
    }
    std::optional<bool> there() override
    {
        if (!before_) return find(*after_).has_value();
        const std::optional<Item> old = find(*before_);
        if (!after_) return !(old && K::asLeft(*old, *before_));
        const std::optional<Item> now = find(*after_);
        return in_.see(now && K::asLeft(*now, *after_) ? std::optional(true) : old && K::asLeft(*old, *before_) ? std::optional(false) : std::nullopt);
    }
    void undone() override { in_.undone(); }
    void putBackUndone(bool undone) override { in_.putBack(!undone); }
    edit::Check checkPutBack(bool over) override
    {
        const std::optional<bool> in = there();
        if (in == false) return nothingThere();
        if (!after_) return goes();
        const std::optional<Item> now = find(*after_);
        if (!now) return refuses(say("{0} is not in the project any more", K::what(*after_)));
        if (K::asLeft(*now, *after_)) return goes();
        return withHis(over ? goes() : refuses(say("{0} was changed", K::what(*after_)), edit::Refusal::HasChanged), { K::value(*now), {} });
    }
    edit::Progress putBack() override
    {
        if (!after_) {
            Item again = *before_;
            return progressOf(K::add(again));
        }
        const Item now = *find(*after_);
        const host::Outcome o = before_ ? K::change(now, *before_) : K::remove(now);
        if (o.ok) in_.putBack();
        return progressOf(o);
    }
    std::optional<edit::Reading> readPutBack() override
    {
        if (!before_) return edit::Reading{ find(*after_) ? edit::Result::NotConfirmed : edit::Result::Applied, std::nullopt, {} };
        const std::optional<Item> now = find(*before_);
        if (!now) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, {} };
        return edit::Reading{ K::asLeft(*now, *before_) ? edit::Result::Applied : edit::Result::DifferentValue, edit::Value{ K::value(*now), {} }, {} };
    }

private:
    std::optional<Item> find(const Item& wanted) const
    {
        std::vector<Item> all = K::all();
        for (const Item& i : all)
            if (K::isSame(i, wanted) && K::asLeft(i, wanted)) return i;
        // One that was there beside it is never it.
        std::erase_if(all, [&](const Item& i) { return std::any_of(others_.begin(), others_.end(), [&](const Item& o) { return K::asLeft(i, o); }); });
        const auto same = [&](const Item& i) { return K::isSame(i, wanted); };
        const auto one = std::find_if(all.begin(), all.end(), same);
        return std::count_if(all.begin(), all.end(), same) == 1 ? std::optional(*one) : std::nullopt;
    }
    static Words nowIs(const Item& now) { return say("{0} is {1} now", K::what(now), K::value(now)); }

    const std::optional<Item> before_;
    std::vector<Item> others_;                      // right before the write
    std::optional<Item> after_;                     // with what Cubase has chosen, once it is written
    const std::shared_ptr<std::optional<Item>> left_ = std::make_shared<std::optional<Item>>();

protected:
    const edit::Description shown_;

private:
    const std::shared_ptr<SongEdit> edit_;
    InPlace in_{ edit_ };
};

// "bar", "beat" and "bars" of the client. `at`: as it is so far; what is not given stays, and a new start keeps the length.
std::string readStretch(const Json& args, TaskDraft& draft, double& start, double& end);

} // namespace cunductor::requests
