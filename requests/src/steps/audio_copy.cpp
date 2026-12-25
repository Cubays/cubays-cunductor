// {"kind":"audio.copy","event":"a-..","track":"t-..","bar":17,"times":2,"shared":false,"name":"Chorus","as":"$chorus"}, or "to":[33,1] for "times"
#include <algorithm>
#include <cmath>

#include "cunductor/counted.h"
#include "cunductor/host.h"
#include "cunductor/texts.h"
#include "event_import.h"
#include "event_pieces.h"
#include "event_plan.h"
#include "event_step.h"
#include "event_tempo.h"
#include "names.h"

namespace cunductor::requests {
namespace {

constexpr int kMaxTimes = 256;

struct Copies {
    ThingRef source;
    std::vector<ThingRef> made;         // from the left
    double cutAt = 0;                   // the last one is longer and cut there; 0 = it is not
    std::string name;                   // "" = that of the source
    bool shared = false;                // audio parts: a change in one shows in the others
    std::vector<host::Bar> bars;        // the first and the last
    std::shared_ptr<std::vector<ThingRef>> events;
    int step = 0;
    bool rests = false;                 // see whyNotAsPlanned
};

class CopiesStep final : public edit::Step {
public:
    CopiesStep(Copies what, edit::Description shown, std::shared_ptr<SongEdit> edit)
        : what_(std::move(what)), track_(what_.made[0]->audio->states[0].track), shown_(std::move(shown)), edit_(std::move(edit)) {}

    edit::Description describe() const override { return shown_; }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }

    edit::Check check() override
    {
        if (const Words other = otherBars(what_.bars); !other.empty()) return changed(other);
        if (const edit::Check c = ready(*what_.source, *edit_, true); c.verdict != edit::Check::Verdict::Go) return c;
        if (!track_->handle) return later();
        const Words other = otherTrack(*track_);
        return other.empty() ? goes() : changed(other);
    }
    edit::Progress write() override
    {
        if (const Words why = whyNotAsPlanned(*what_.source, what_.rests); !why.empty()) return { edit::Progress::Status::Nothing, why };
        for (const ThingRef& copy : what_.made) {
            const double start = copy->audio->states[0].is.start;
            host::Outcome o = what_.shared ? host::shareEvent(what_.source->handle, start, copy->handle) : host::copyEvent(what_.source->handle, track_->handle, start, copy->handle);
            copy->visit = host::visit();
            const bool cut = what_.cutAt && copy == what_.made.back();
            if (const std::optional<host::AudioEvent> now = o.ok && cut ? readNow(*copy) : std::nullopt; now && now->isPart && now->end < what_.cutAt + host::kSamePlace)
                return { edit::Progress::Status::Nothing, partOfOtherLength() };
            uint64_t first = 0, rest = 0;
            if (o.ok && cut && (o = host::cutEvent(copy->handle, what_.cutAt, first, rest)).ok) {
                copy->handle = first;
                o = host::deleteEvents({ rest });
            }
            if (o.ok && !what_.name.empty()) o = host::changeEvent(copy->handle, { .name = what_.name });
            if (!o.ok) return progressOf(o);
            // The next one begins at its end, and "to" is counted by its length.
            if (copy->audio->states[0].is.isPart) seeWhereTheyAre({ copy }, what_.step, false);
            if (const Words why = whyNotAsPlanned(*copy, what_.made.size() > 1 || what_.cutAt); !why.empty()) return { edit::Progress::Status::Nothing, why };
        }
        arriveAll(*what_.events, what_.step, true);
        return { edit::Progress::Status::Done, {} };
    }
    std::optional<edit::Reading> readBack() override
    {
        for (const ThingRef& copy : what_.made) {
            if (copy->audio->takenOut) continue;
            const std::optional<host::AudioEvent> now = readNow(*copy);
            if (!now) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("the copy is not in the project") };
            if (!isAsIn(*copy, *now, kPlace | kTrack | kLength, what_.step, true)) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("the copy is not where it was meant to be") };
            remember(*copy);
        }
        return edit::Reading{ edit::Result::Applied, std::nullopt, {} };
    }

    void undone() override { there_ = false; }
    std::optional<bool> there() override
    {
        bool any = false;
        for (const ThingRef& copy : what_.made) {
            if (!atHand(*copy)) return there_;
            any |= host::readEvent(copy->handle) || !piecesOf(*copy).empty();
        }
        return there_ = any;
    }
    edit::Check checkPutBack(bool over) override
    {
        if (there() == false) return nothingThere();
        Since since;
        for (const ThingRef& copy : what_.made) {
            const std::optional<host::AudioEvent> now = readNow(*copy);
            if (now && now->locked) return refuses(say("{0} is locked in Cubase", say("the audio")));
            if (!piecesOf(*copy).empty()) since.was(say("the audio was cut"));
            changedSince(*copy, since);         // one he has deleted is gone, and that is what is asked for
        }
        return since.check(over);
    }
    edit::Progress putBack() override
    {
        std::vector<uint64_t> going;
        for (const ThingRef& copy : what_.made) {
            if (readNow(*copy)) going.push_back(copy->handle);
            for (const host::AudioEvent& piece : piecesOf(*copy)) going.push_back(piece.id);
        }
        return going.empty() ? edit::Progress{ edit::Progress::Status::Done, {} } : progressOf(host::deleteEvents(going));
    }
    std::optional<edit::Reading> readPutBack() override
    {
        return edit::Reading{ there() == false ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt, {} };
    }

private:
    const Copies what_;
    const ThingRef track_;
    const edit::Description shown_;
    const std::shared_ptr<SongEdit> edit_;
    std::optional<bool> there_;             // as last seen
};

} // namespace

MadeStep audioCopy(const Json& args, TaskDraft& draft)
{
    if (const std::string why = host::audioMissing(); !why.empty() || !draft.song()) return noStep("unavailable", "Audio events cannot be copied here: " + why + '.');
    const Meant source = eventMeant(args["event"].str(), draft);
    if (!source.thing) return noStep(source.reason, source.why);
    const ThingRef& from = source.thing;
    const Audio::State whole = from->audio->last();
    const Meant to = args["track"].isNull() ? Meant{ whole.track, "", {} } : trackMeant(args["track"].str(), draft);
    if (!to.thing) return noStep(to.reason, to.why);
    const ThingRef track = to.thing;
    if (track->type != "audio") return noStep("wrong_kind", "Audio events go on audio tracks. " + typeOf(*track) + '.');
    if (!args["times"].isNull() && !args["to"].isNull()) return noStep("bad_step", "\"times\" and \"to\" exclude each other.");
    int64_t times = args["times"].intOr(args["times"].isNull() ? 1 : 0);
    if (times < 1 || times > kMaxTimes) return noStep("bad_step", "\"times\" is 1 to " + std::to_string(kMaxTimes) + '.');

    Copies w;
    w.source = from;
    w.events = draft.events;
    w.step = (int)draft.step;
    if (!args["name"].isNull() && (w.name = cleanName(args["name"])).empty()) return noStep("bad_name", "The \"name\" of an audio event has 1 to " + std::to_string(kMaxName) + " characters.");
    if ((args["bar"].isNull() && args["beat"].isNull()) || times > 1 || !args["to"].isNull())
        if (std::string why = lengthOpen(whole); !why.empty()) return noStep("length_unknown", std::move(why));
    double start = whole.is.end;                // right behind it
    if (!args["bar"].isNull() || !args["beat"].isNull())
        if (const std::string why = readPlace(args["bar"], args["beat"].isNull() ? Json(1) : args["beat"], draft.bars, start); !why.empty()) return noStep("out_of_range", why + '.');
    // Of an audio part also the length is another one there, and shared copies are counted from where it is.
    w.rests = ((args["bar"].isNull() && args["beat"].isNull()) || (whole.is.isPart && (times > 1 || !args["to"].isNull() || args["shared"].boolOr(false)))) && elsewhere(whole, draft);
    double until = 0;
    if (!args["to"].isNull()) {
        const std::vector<Json>& at = args["to"].items();
        if (at.size() != 2) return noStep("bad_step", "\"to\" is [bar, beat], where the copies end.");
        if (const std::string why = readPlace(at[0], at[1], draft.bars, until); !why.empty()) return noStep("out_of_range", why + '.');
        if (until <= start + host::kSamePlace) return noStep("out_of_range", "\"to\" has to be after the start of the first copy, which is " + placeText(start, draft.bars) + '.');
        times = kMaxTimes;
    }

    if ((w.shared = args["shared"].boolOr(false))) {
        if (!whole.is.isPart) return noStep("wrong_kind", "Only an audio part has shared copies. This is a single audio event: leave \"shared\" out.");
        if (track != whole.track) return noStep("bad_step", "Shared copies stay on the track of the audio part.");
        if (until || !w.name.empty()) return noStep("bad_step", "Shared copies are whole and called as the audio part is: \"shared\" goes without \"to\" and \"name\".");
        if (start < whole.is.start + 1.0 / 480) return noStep("out_of_range", "Shared copies go behind the audio part, which starts at " + placeText(whole.is.start, draft.bars) + '.');
    }
    const double first = start;
    for (int64_t i = 0; i < times && (!until || start < until - 1e-3); ++i) {
        Audio::State s = whole;
        s.track = track;
        s.before.reset(), s.after.reset();
        s.is.selected = s.is.locked = false;
        if (!w.name.empty()) s.is.name = w.name, s.is.ownName = true;
        if (const std::string why = moveTo(s, start, draft); !why.empty()) return noStep("out_of_range", until ? why + " The whole copy has to fit before it is cut." : why);
        start = s.is.end;
        if (until && start > until + 1e-3) {
            Audio::State rest;
            if (const std::string why = cutAt(s, rest, until, draft); !why.empty()) return noStep("out_of_range", why);
            w.cutAt = until;
        }
        const ThingRef copy = newEvent(std::move(s), draft);
        copy->copied = true;
        copy->audio->clip = from->audio->clip;
        track->events.push_back(copy);
        const Json as = args["as"].isNull() || !i ? args["as"] : Json(args["as"].str() + "-" + std::to_string(i + 1));
        if (std::string why = callIt(as, copy, draft); !why.empty()) return noStep("bad_name", std::move(why));
        w.made.push_back(copy);
        draft.touches(copy);
    }
    if (until && start < until - 1e-3) return noStep("out_of_range", "That would be more than " + std::to_string(kMaxTimes) + " copies. Copy a longer piece, or go there in two steps.");
    const double end = w.cutAt ? w.cutAt : start;
    for (double at : { first, end - 2 * host::kSamePlace })
        if (const auto bar = draft.bars.around(at)) w.bars.push_back(*bar);

    edit::Description d;
    d.action = edit::Action::Create;
    d.noun = say("audio event");
    d.count = (int32_t)w.made.size();
    d.target = { track->label, w.made[0]->label };
    d.title = track == whole.track ? say("Copy audio {0} on {1}", from->label, track->label) : say("Copy audio {0} from {1} to {2}", from->label, whole.track->label, track->label);
    d.wanted.text = barsOf(first, end, draft.bars);
    if (w.shared) d.wanted.text = say(texts::kPair, d.wanted.text, say("shared"));
    d.needs = needsFor(*from);
    if (track->made) need(d.needs, track->step);
    const ThingRef one = w.made[0];
    return { std::make_unique<CopiesStep>(std::move(w), std::move(d), draft.edit()), {}, [one] { return atHand(*one) ? host::eventId(one->handle) : std::string(); }, {}, {}, {}, {} };
}

} // namespace cunductor::requests
