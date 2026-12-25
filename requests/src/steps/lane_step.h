// A step that writes a range of what the whole song has once: the tempo, the time signatures, the chords. The steps of one task
// share how it is after each of them, so each looks only for what it changes itself, and he can change the rest.
//
// L, what differs:
//   State, Item, items(state) (from the left), placeOf(item), same(item, item), whole(a, b) (they differ as a whole, not by their items)
//   std::optional<State> read()
//   Outcome put(state, Span)                         in the open edit, as `state` has it there
//   Words text(state, Span), std::string record(state, Span)        what there is; the same in the keys of the step, "" = the text says it
//   Words noun(), nowIs(text)                        "tempo", "the tempo is 90 BPM now"
//   bool checksAll                                   the check before the write looks at the whole song
#pragma once
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "../curve_math.h"
#include "cunductor/counted.h"
#include "cunductor/texts.h"
#include "in_place.h"
#include "list.h"
#include "song_plan.h"

namespace cunductor::requests {

struct Span {
    double from = 0, to = plan::kWhole;             // quarter notes, or bars; `to` is not in it

    bool has(double at) const { return at > from - curves::kNear && at < to - curves::kNear; }
};

template <class L>
struct LaneOfTask {
    struct Written {
        size_t step;                                // of the task
        Span at;
    };
    std::vector<typename L::State> states;          // as read, after the first of its steps, ...
    std::vector<Written> steps;
    size_t written = 0;                             // of the steps
};

template <class L>
class LaneStep : public edit::Step {
public:
    using State = typename L::State;

    LaneStep(std::shared_ptr<LaneOfTask<L>> lane, edit::Description shown, std::shared_ptr<SongEdit> edit)
        : lane_(std::move(lane)), number_(lane_->steps.size()), at_(lane_->steps.back().at), shown_(std::move(shown)), edit_(std::move(edit)) {}

    edit::Description describe() const override { return shown_; }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }

    edit::Check check() override
    {
        if (const Words why = edit_->cannot(); !why.empty()) return refuses(why);
        const std::optional<State> now = L::read();
        if (!now) return refuses(cannotRead());
        return sameIn(*now, lane_->states[lane_->written], L::checksAll ? Span{} : at_) ? goes() : changed(nowIs(*now));
    }
    edit::Progress write() override
    {
        const host::Outcome o = put(lane_->states[number_]);
        if (o.ok) lane_->written = number_, in_.written();
        return progressOf(o);
    }
    std::optional<edit::Reading> readBack() override { return reading(number_, lane_->states.size(), shown_.wanted); }
    std::optional<bool> there() override
    {
        const std::optional<State> now = L::read();
        return in_.see(now ? isIn(*now) : std::nullopt);
    }
    void undone() override { in_.undone(); }
    void putBackUndone(bool undone) override { in_.putBack(!undone); }

    edit::Check checkPutBack(bool over) override
    {
        const std::optional<State> now = L::read();
        if (!now) return refuses(cannotRead());
        if (const std::optional<bool> in = isIn(*now)) return *in ? goes() : nothingThere();
        return withHis(over ? goes() : refuses(say("the {0} was changed", L::noun()), edit::Refusal::HasChanged), { L::text(*now, at_), {} }, [now = *now, at = at_] { return L::record(now, at); });
    }
    edit::Progress putBack() override
    {
        const host::Outcome o = put(lane_->states[number_ - 1]);
        if (o.ok) in_.putBack();
        return progressOf(o);
    }
    std::optional<edit::Reading> readPutBack() override
    {
        std::optional<edit::Reading> r = reading(0, number_, shown_.old);
        if (r->reached && r->reached->text.empty()) r->reached.reset();         // there was nothing, and the step says so
        return r;
    }

protected:
    virtual host::Outcome put(const State& state) { return L::put(state, at_); }

private:
    static bool sameIn(const State& a, const State& b, const Span& at)
    {
        if (L::whole(a, b)) return false;
        std::vector<typename L::Item> in[2];
        for (int i = 0; i < 2; ++i)
            for (const auto& x : L::items(i ? b : a))
                if (at.has(L::placeOf(x))) in[i].push_back(x);
        return std::equal(in[0].begin(), in[0].end(), in[1].begin(), in[1].end(), L::same);
    }
    bool isOneOf(const State& now, size_t from, size_t to) const
    {
        for (size_t i = from; i < to; ++i)
            if (sameIn(now, lane_->states[i], at_)) return true;
        return false;
    }
    // None = he has changed it. Where two steps lead back to what was there, only the runs tell.
    std::optional<bool> isIn(const State& now)
    {
        const bool in = isOneOf(now, number_, lane_->states.size()), out = isOneOf(now, 0, number_);
        return in && out ? std::optional(in_.still()) : in ? std::optional(true) : out ? std::optional(false) : std::nullopt;
    }
    std::optional<edit::Reading> reading(size_t from, size_t to, const edit::Value& wanted) const
    {
        const std::optional<State> now = L::read();
        if (!now) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, {} };
        if (isOneOf(*now, from, to)) return edit::Reading{ edit::Result::Applied, wanted, {} };
        return edit::Reading{ edit::Result::DifferentValue, edit::Value{ L::text(*now, at_), {} }, {} };
    }
    Words nowIs(const State& now) const { return L::nowIs(L::text(now, at_)); }
    static Words cannotRead() { return say("the {0} cannot be read now", L::noun()); }

protected:
    const std::shared_ptr<LaneOfTask<L>> lane_;
    const size_t number_;                           // its state is behind this one of the lane's steps, from 1
    const Span at_;
    const edit::Description shown_;

private:
    const std::shared_ptr<SongEdit> edit_;
    InPlace in_{ edit_ };
};

// What the lane is for the step at hand: as the ones before it leave it. NULL = it cannot be read.
template <class L>
std::shared_ptr<LaneOfTask<L>> laneOf(TaskDraft& draft)
{
    const auto lane = draft.shared<LaneOfTask<L>>();
    if (lane->states.empty()) {
        std::optional<typename L::State> now = L::read();
        if (!now) return nullptr;
        lane->states.push_back(std::move(*now));
    }
    return lane;
}

// Notes that the step at hand makes `wanted` of it. False = it is that already.
template <class L>
bool plans(LaneOfTask<L>& lane, typename L::State wanted, edit::Description& shown, const TaskDraft& draft)
{
    const auto& old = lane.states.back();
    Span at;
    if (!L::whole(old, wanted)) {
        const auto a = L::items(old), b = L::items(wanted);
        size_t first = 0, last = 0;
        while (first < a.size() && first < b.size() && L::same(a[first], b[first])) ++first;
        if (first == a.size() && first == b.size()) return false;
        while (last < a.size() - first && last < b.size() - first && L::same(a[a.size() - 1 - last], b[b.size() - 1 - last])) ++last;
        at.from = plan::kWhole;
        if (first < a.size() - last) at.from = L::placeOf(a[first]);
        if (first < b.size() - last) at.from = std::min(at.from, L::placeOf(b[first]));
        if (last) at.to = L::placeOf(a[a.size() - last]);
    }
    for (const auto& s : lane.steps)
        if (s.at.from < at.to && at.from < s.at.to) shown.needs.push_back(s.step);
    lane.steps.push_back({ draft.step, at });
    lane.states.push_back(std::move(wanted));
    return true;
}

} // namespace cunductor::requests
