// {"kind":"audio.glue","events":["a-..","a-.."],"as":"$whole"}: the first from the left goes on as the whole
#include <algorithm>
#include <cmath>

#include "cunductor/counted.h"
#include "cunductor/host.h"
#include "cunductor/texts.h"
#include "event_import.h"
#include "event_plan.h"
#include "event_tempo.h"
#include "event_thing.h"
#include "list.h"
#include "names.h"
#include "remake.h"

namespace cunductor::requests {
namespace {

constexpr size_t kMostEvents = 64;

class GlueStep final : public edit::Step {
public:
    GlueStep(std::vector<ThingRef> all, std::shared_ptr<Remake> remake, bool rests, int step, edit::Description shown, std::shared_ptr<std::vector<ThingRef>> events, std::shared_ptr<SongEdit> edit)
        : all_(std::move(all)), remake_(std::move(remake)), rests_(rests), step_(step), shown_(std::move(shown)), events_(std::move(events)), edit_(std::move(edit)) {}

    edit::Description describe() const override { return shown_; }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }
    Words onlyByUndo() override { return edit::undoBringsItBack(); }

    edit::Check check() override
    {
        for (const ThingRef& e : all_)
            if (const edit::Check c = ready(*e, *edit_); c.verdict != edit::Check::Verdict::Go) return c;
        return goes();
    }
    edit::Progress write() override
    {
        for (const ThingRef& e : all_)
            if (const Words why = whyNotAsPlanned(*e, rests_); !why.empty()) return { edit::Progress::Status::Nothing, why };
        remake_->begin(all_);
        uint64_t made = 0;
        const host::Outcome o = host::glueEvents(remake_->was, made);
        if (!o.ok) return progressOf(o);
        all_[0]->handle = made;
        for (size_t i = 1; i < all_.size(); ++i) all_[i]->audio->takenOut = true;
        arriveAll(*events_, step_, true);
        return progressOf(o);
    }
    std::optional<edit::Reading> readBack() override
    {
        if (all_[0]->audio->takenOut) return edit::Reading{ edit::Result::Applied, std::nullopt, {} };
        const std::optional<host::AudioEvent> now = readNow(*all_[0]);
        if (!now || !isAsIn(*all_[0], *now, kPlace | kTrack | kLength, step_, true)) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("the audio is not where it was meant to be") };
        remember(*all_[0]);
        return edit::Reading{ edit::Result::Applied, std::nullopt, {} };
    }

    void undone() override { remake_->there = false; }
    std::optional<bool> there() override { return remake_->look(); }
    edit::Check checkPutBack(bool) override
    {
        if (there() == false) return nothingThere();
        return remake_->visit == host::visit() ? goes() : refuses(say("{0} cannot be brought back since another project was active", say("the audio")));
    }
    edit::Progress putBack() override { return { edit::Progress::Status::Nothing, edit::undoBringsItBack() }; }
    std::optional<edit::Reading> readPutBack() override { return edit::Reading{ there() == false ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt, {} }; }

private:
    const std::vector<ThingRef> all_;   // from the left; the first one goes on as the whole
    const std::shared_ptr<Remake> remake_;
    const bool rests_;                  // see whyNotAsPlanned
    const int step_;
    const edit::Description shown_;
    const std::shared_ptr<std::vector<ThingRef>> events_;
    const std::shared_ptr<SongEdit> edit_;
};

// Two halves of one event, as a cut leaves them: Cubase makes it whole again. Anything else goes into an audio part.
bool isCut(const ThingRef& a, const ThingRef& b)
{
    const auto near = [](double x, double y) { return std::fabs(x - y) < 1e-3; };
    const host::AudioEvent &one = a->audio->last().is, &two = b->audio->last().is;
    return !one.isPart && !two.isPart && a->audio->clip.file == b->audio->clip.file && near(one.endSeconds, two.startSeconds) && near(one.stretch, two.stretch) && near(one.offset + one.seconds(), two.offset);
}

} // namespace

MadeStep audioGlue(const Json& args, TaskDraft& draft)
{
    if (const std::string why = host::audioMissing(); !why.empty() || !draft.song()) return noStep("unavailable", "Audio events cannot be glued here: " + why + '.');
    const std::vector<Json>& refs = args["events"].items();
    if (refs.size() < 2 || refs.size() > kMostEvents) return noStep("bad_step", "\"events\" are 2 to " + std::to_string(kMostEvents) + " audio events of one track.");
    std::vector<ThingRef> all;
    for (const Json& ref : refs) {
        const Meant event = eventMeant(ref.str(), draft);
        if (!event.thing) return noStep(event.reason, event.why);
        if (std::find(all.begin(), all.end(), event.thing) != all.end()) return noStep("bad_step", "\"events\" names the same audio event twice.");
        if (const std::string why = whyNot(*event.thing); !why.empty()) return noStep("locked", why);
        if (!all.empty() && event.thing->audio->last().track != all[0]->audio->last().track) return noStep("wrong_kind", "Only audio events of one track can be glued. Move them to one track first with audio.move.");
        if (std::string why = lengthOpen(event.thing->audio->last()); !why.empty()) return noStep("length_unknown", std::move(why));
        all.push_back(event.thing);
    }
    std::stable_sort(all.begin(), all.end(), [](const ThingRef& a, const ThingRef& b) { return a->audio->last().is.start < b->audio->last().is.start; });
    const ThingRef whole = all[0], track = whole->audio->last().track;
    const bool one = all.size() == 2 && isCut(all[0], all[1]);

    edit::Description d;
    std::vector<Words> ranges;
    const host::AudioEvent* last = &whole->audio->last().is;
    int holds = 0;
    bool rests = false;
    for (const ThingRef& e : all) {
        const host::AudioEvent& is = e->audio->last().is;
        ranges.push_back(barsOf(is.start, is.end, draft.bars));
        rests |= elsewhere(e->audio->last(), draft).has_value();
        holds += is.isPart ? is.holds : 1;
        if (is.end > last->end) last = &is;
        for (const size_t s : needsToRemake(*e)) need(d.needs, s);
    }
    const double end = last->end, endSeconds = last->endSeconds, fadeOut = last->fadeOut;
    for (const ThingRef& e : all) {
        if (const ThingRef before = e->audio->last().before.lock()) crossfadeOff(before, draft);
        crossfadeOff(e, draft);
    }
    Audio::State& s = nextState(whole, draft);
    s.linearAt.reset();
    s.is.end = end, s.is.endSeconds = endSeconds;
    if (one) s.is.fadeOut = fadeOut;
    else {
        s.is.isPart = s.is.ownName = true;
        s.is.holds = holds;
        s.is.offset = s.is.volume = s.is.fadeIn = s.is.fadeOut = s.is.pitch = 0;
        s.is.stretch = 1;
        s.is.musical = false;
        whole->audio->clip = {};
    }
    whole->audio->root = draft.step;
    for (size_t i = 1; i < all.size(); ++i) {
        nextState(all[i], draft);
        all[i]->audio->deleted = true;
    }
    d.noun = say("audio event");
    d.count = (int32_t)all.size();
    d.target = { track->label, whole->label };
    d.title = say("Glue audio {0} on {1}", whole->label, track->label);
    d.old.text = listOf(ranges, 3);
    d.wanted.text = barsOf(s.is.start, end, draft.bars);
    d.note = say("Put back only as the newest change");
    if (std::string why = callIt(args["as"], whole, draft); !why.empty()) return noStep("bad_name", std::move(why));
    const auto remake = std::make_shared<Remake>();
    remake->edit = draft.edit();
    draft.touches(whole);
    return { std::make_unique<GlueStep>(std::move(all), remake, rests, (int)draft.step, std::move(d), draft.events, draft.edit()), {},
             [whole] { return atHand(*whole) && host::readEvent(whole->handle) ? host::eventId(whole->handle) : std::string(); }, {}, {}, {}, {}, [whole, remake] {
                 if (remake->look()) {
                     const std::optional<host::AudioEvent> now = readNow(*whole);
                     return now ? Json::object().set("audio_part", now->isPart) : Json::object();
                 }
                 Json ids = Json::array();
                 for (const uint64_t event : remake->back()) ids.push(host::eventId(event));
                 return ids.items().empty() ? Json::object() : Json::object().set("events", std::move(ids));
             } };
}

} // namespace cunductor::requests
