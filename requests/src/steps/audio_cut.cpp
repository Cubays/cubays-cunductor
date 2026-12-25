// {"kind":"audio.cut","event":"a-..","bar":9,"beat":1,"as":"$second"}: "event" goes on as the first half, "as" is the second one
#include "cunductor/counted.h"
#include "cunductor/host.h"
#include "cunductor/texts.h"
#include "event_pieces.h"
#include "event_plan.h"
#include "event_step.h"
#include "event_tempo.h"
#include "names.h"

namespace cunductor::requests {
namespace {

// Put back: the halves go, and the whole one is written again from the copy that was kept.
class CutStep final : public edit::Step {
public:
    CutStep(ThingRef first, ThingRef second, double at, bool rests, int step, edit::Description shown, std::shared_ptr<std::vector<ThingRef>> events, std::shared_ptr<SongEdit> edit)
        : first_(std::move(first)), second_(std::move(second)), at_(at), rests_(rests), step_(step), shown_(std::move(shown)), events_(std::move(events)), edit_(std::move(edit)) {}

    edit::Description describe() const override { return shown_; }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }
    Words onlyByUndo() override { return kept_ && visit_ == host::visit() ? Words() : edit::undoBringsItBack(); }

    edit::Check check() override { return ready(*first_, *edit_); }
    edit::Progress write() override
    {
        if (const Words why = whyNotAsPlanned(*first_, rests_); !why.empty()) return { edit::Progress::Status::Nothing, why };
        kept_ = host::KeptEvent::of(first_->handle);
        visit_ = host::visit();
        uint64_t before = 0, after = 0;
        const host::Outcome o = host::cutEvent(first_->handle, at_, before, after);
        if (!o.ok) return progressOf(o);
        first_->handle = before, second_->handle = after;
        second_->visit = visit_;
        arriveAll(*events_, step_, true);
        return progressOf(o);
    }
    std::optional<edit::Reading> readBack() override
    {
        for (const ThingRef& half : { first_, second_ }) {
            const std::optional<host::AudioEvent> now = readNow(*half);
            if (half->audio->takenOut) continue;
            if (!now || !isAsIn(*half, *now, kPlace | kTrack | kLength, step_, true)) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("the two halves are not in the project") };
            remember(*half);
        }
        return edit::Reading{ edit::Result::Applied, std::nullopt, {} };
    }

    void undone() override { there_ = false; }
    std::optional<bool> there() override
    {
        bool whole = false, any = false;
        for (const ThingRef& half : { first_, second_ }) {
            if (!atHand(*half)) return there_;
            any |= deletedByUs(*half) || host::readEvent(half->handle) || !piecesOf(*half).empty();
        }
        if (host::readEvent(first_->handle)) whole = stateOf(*first_, step_, false).ids.contains(first_->handle);
        return there_ = any && !whole;
    }
    edit::Check checkPutBack(bool over) override
    {
        if (there() == false) return nothingThere();
        Since since;
        for (const ThingRef& half : { first_, second_ }) {
            if (!atHand(*half)) return refuses(whyNotAtHand(*half, say("the audio")));
            const std::optional<host::AudioEvent> now = readNow(*half);
            if (now && now->locked) return refuses(say("{0} is locked in Cubase", say("the audio")));
            if (!now && !half->audio->takenOut) since.was(piecesOf(*half).empty() ? say("one of the two halves was deleted") : say("the audio was cut"));
            changedSince(*half, since);
        }
        return since.check(over);
    }
    edit::Progress putBack() override
    {
        std::vector<uint64_t> halves;
        for (const ThingRef& half : { first_, second_ }) {
            if (readNow(*half)) halves.push_back(half->handle);
            for (const host::AudioEvent& piece : piecesOf(*half)) halves.push_back(piece.id);
        }
        if (!halves.empty())
            if (const host::Outcome o = host::deleteEvents(halves); !o.ok) return progressOf(o);
        const Audio::State& was = stateOf(*first_, step_, false);
        uint64_t again = 0;
        if (const host::Outcome o = kept_->writeAgain(was.track->handle, again); !o.ok) return progressOf(o);
        first_->handle = again;
        arriveAll(*events_, step_, false);
        return progressOf(crossfadeAgain(*first_, was));
    }
    std::optional<edit::Reading> readPutBack() override
    {
        const Words missing = crossfadeMissing(*first_, stateOf(*first_, step_, false));
        return edit::Reading{ there() == false ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt, missing.empty() ? missing : say("{0} did not come back", missing) };
    }

private:
    const ThingRef first_, second_;
    const double at_;
    const bool rests_;                      // see whyNotAsPlanned
    const int step_;
    const edit::Description shown_;
    const std::shared_ptr<std::vector<ThingRef>> events_;
    const std::shared_ptr<SongEdit> edit_;
    std::unique_ptr<host::KeptEvent> kept_;
    uint64_t visit_ = 0;                    // the one it was kept in
    std::optional<bool> there_;             // as last seen
};

} // namespace

MadeStep audioCut(const Json& args, TaskDraft& draft)
{
    if (const std::string why = host::audioMissing(); !why.empty() || !draft.song()) return noStep("unavailable", "Audio events cannot be cut here: " + why + '.');
    const Meant event = eventMeant(args["event"].str(), draft);
    if (!event.thing) return noStep(event.reason, event.why);
    const ThingRef& e = event.thing;
    if (const std::string why = whyNot(*e); !why.empty()) return noStep("locked", why);
    double at = 0;
    if (const std::string why = readPlace(args["bar"], args["beat"].isNull() ? Json(1) : args["beat"], draft.bars, at); !why.empty()) return noStep("out_of_range", why + '.');
    const bool rests = elsewhere(e->audio->last(), draft).has_value();
    Audio::State first = e->audio->last(), rest;
    if (const std::string why = cutAt(first, rest, at, draft); !why.empty()) return noStep("out_of_range", why);

    const int step = (int)draft.step;
    edit::Description d;
    d.noun = say("audio event");
    d.target = { first.track->label, e->label };
    d.title = say("Cut audio {0} on {1}", e->label, first.track->label);
    d.old.text = barsOf(e->audio->last().is.start, e->audio->last().is.end, draft.bars);
    d.wanted.text = say(texts::kPair, barsOf(first.is.start, at, draft.bars), barsOf(at, rest.is.end, draft.bars));
    d.needs = needsToRemake(*e);
    if (!host::KeptEvent::can()) d.note = say("Put back only as the newest change");

    const ThingRef after = e->audio->last().after.lock();
    if (after) crossfadeOff(e, draft);
    Audio::State& s = nextState(e, draft);
    s.is = first.is, s.linearAt = first.linearAt;
    e->audio->root = draft.step;
    rest.after.reset();
    const ThingRef second = newEvent(std::move(rest), draft);
    second->copied = e->copied;
    second->audio->clip = e->audio->clip;
    second->audio->moved = e->audio->moved;
    if (after) {
        second->audio->states.back().after = after;
        nextState(after, draft).before = second;
    }
    second->audio->madeStill = [whole = std::weak_ptr<Thing>(e), step] {
        const ThingRef w = whole.lock();
        if (!w || !atHand(*w)) return true;
        return host::readEvent(w->handle) ? !stateOf(*w, step, false).ids.contains(w->handle) : deletedByUs(*w);
    };
    first.track->events.push_back(second);
    if (std::string why = callIt(args["as"], second, draft); !why.empty()) return noStep("bad_name", std::move(why));
    for (const ThingRef& half : { e, second }) draft.touches(half);
    return { std::make_unique<CutStep>(e, second, at, rests, step, std::move(d), draft.events, draft.edit()), {},
             [second] { return atHand(*second) ? host::eventId(second->handle) : std::string(); }, {}, {}, {}, {},
             [e, step] {
                 Json back = backAs(*e, step);
                 return !back.members().empty() || !readNow(*e) ? back : Json::object().set("first", host::eventId(e->handle));
             } };
}

} // namespace cunductor::requests
