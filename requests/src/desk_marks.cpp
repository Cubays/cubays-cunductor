// The frames in the project window around what the last round has written: from its first task until the next round begins to
// write, the round goes back, he clears them or another project is active.
#include <algorithm>
#include <utility>

#include "desk.h"

namespace cunductor::requests {

host::Marked Desk::writtenBy(uint64_t round, uint64_t after) const
{
    host::Marked all;
    for (const Kept& k : kept_) {
        const edit::Receipt* r = k.round == round && k.number > after ? receiptOf(k) : nullptr;
        if (!r || r->project != out_.host.activeProject()) continue;
        for (size_t i = 0; i < r->steps.size() && i < k.touched.size(); ++i)
            if (r->steps[i].inPlace())
                for (const auto& add : k.touched[i]) add(all);
    }
    for (std::vector<uint64_t>* list : { &all.tracks, &all.parts, &all.events }) {
        std::sort(list->begin(), list->end());
        list->erase(std::unique(list->begin(), list->end()), list->end());
    }
    return all;
}

// 0 = none from now on.
void Desk::marksFor(uint64_t round)
{
    if (marksOf_ == round) return;
    marksOf_ = out_.mark({}) ? round : 0;
    marksAfter_ = 0;
    marked_ = {};
}

// Something can come into a frame or out of one without a task: his Undo, his Redo.
bool Desk::framing() const
{
    return marksOf_ && out_.marksWanted() && std::any_of(kept_.begin(), kept_.end(), [&](const Kept& k) { return k.round == marksOf_ && k.number > marksAfter_; });
}

void Desk::frame()
{
    if (!marksOf_) return;
    if (std::exchange(marksOld_, false) && !going())
        for (const Kept& k : kept_)
            if (k.round == marksOf_ && receiptOf(k) && !look(k)) return void(marksOld_ = true);
    host::Marked now = framing() ? writtenBy(marksOf_, marksAfter_) : host::Marked();
    if (now == marked_) return;
    out_.mark(now);
    marked_ = std::move(now);
}

void Desk::marksChanged()
{
    if (closed_) return;
    marksOld_ = true;               // nobody has looked while it was off
    frame();
    refresh();
    if (framing() && !going()) out_.callMeIn(kWatchMs);
}

void Desk::clearMarks()
{
    marksAfter_ = going() && !backwards_ ? numbers_ - 1 : numbers_;         // what runs has written nothing he has seen
    frame();
    refresh();
}

void Desk::showTracks(uint64_t round)
{
    if (!closed_ && !going()) out_.showTracks(writtenBy(round, 0));
}

} // namespace cunductor::requests
