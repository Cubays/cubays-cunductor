// {"kind":"audio_clip.set","event":"a-..","musical_mode":false}: the file behind an audio event, for every event that shows it.
// Also "bpm":100, "signature":"3/4", "bars":4 with "beats":2.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "cunductor/counted.h"
#include "cunductor/host.h"
#include "cunductor/texts.h"
#include "event_import.h"
#include "event_plan.h"
#include "event_thing.h"
#include "event_tempo.h"
#include "list.h"
#include "names.h"
#include "song_clock.h"

namespace cunductor::requests {
namespace {

constexpr double kSlowest = 20, kFastest = 500;         // BPM, as the core takes it
constexpr size_t kMostTold = 40;

double rounded(double v, double steps) { return std::round(v * steps) / steps; }
bool sameTempo(double a, double b) { return std::fabs(a - b) < 0.01; }
std::string number(double v)
{
    char text[32];
    snprintf(text, sizeof text, "%.6g", rounded(v, 1e2));
    return text;
}
std::string signatureText(const host::AudioClip& c) { return std::to_string(c.beatsInBar) + '/' + std::to_string(c.unit); }
double quartersIn(int bars, int beats, const host::AudioClip& c) { return (bars * c.beatsInBar + beats) * 4.0 / c.unit; }

// What `change` names, as the clip has it.
Words textOf(const host::AudioClip& c, const host::ClipChange& change)
{
    std::vector<Words> all;
    if (change.musical) all.push_back(c.musical ? say("Follow Tempo") : say("no Follow Tempo"));
    if (change.bpm || change.length) all.push_back(c.bpm > 0 ? Words(number(c.bpm) + " BPM") : say("no tempo"));
    if (change.signature) all.push_back(signatureText(c));
    if (change.length) all.push_back(say("{0} beats long", number(c.bars * c.beatsInBar + c.beats)));
    Words one = all[0];
    for (size_t i = 1; i < all.size(); ++i) one = say(texts::kPair, one, all[i]);
    return one;
}

// The event once the clip is `now` instead of `was`: in Musical Mode as many quarter notes as its sound has at the tempo of the clip,
// else as many seconds. It keeps its start.
void convert(Audio::State& s, const host::AudioClip& was, const host::AudioClip& now, TaskDraft& draft)
{
    host::AudioEvent& e = s.is;
    const double before = e.seconds(), sound = was.musical && was.bpm > 0 ? (e.end - e.start) * 60 / was.bpm : before / e.stretch;
    if (now.musical) {
        e.end = e.start + sound * now.bpm / 60;
        e.endSeconds = secondsAt(e.end, draft).value_or(e.startSeconds + before);
    } else {
        e.endSeconds = e.startSeconds + sound;
        e.end = placeAt(e.endSeconds, draft).value_or(e.end);
    }
    e.offset *= e.seconds() / before;
    e.stretch = 1;
    e.musical = now.musical;
    e.fadeIn = std::min(e.fadeIn, e.seconds());
    e.fadeOut = std::min(e.fadeOut, e.seconds() - e.fadeIn);
    s.linearAt.reset();
}

class ClipSetStep final : public edit::Step {
public:
    ClipSetStep(ThingRef event, host::ClipChange change, int step, edit::Description shown, std::shared_ptr<std::vector<ThingRef>> events, std::shared_ptr<SongEdit> edit)
        : event_(std::move(event)), change_(std::move(change)), step_(step), shown_(std::move(shown)), events_(std::move(events)), edit_(std::move(edit)) {}

    edit::Description describe() const override { return shown_; }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }
    Words onlyByUndo() override { return edit::undoBringsItBack(); }

    edit::Check check() override { return ready(*event_, *edit_, true); }
    edit::Progress write() override
    {
        const host::Outcome o = host::changeClip(event_->handle, change_);
        if (o.ok) arriveAll(*events_, step_, true);
        return progressOf(o);
    }
    std::optional<edit::Reading> readBack() override
    {
        const std::optional<host::AudioClip> now = atHand(*event_) ? host::clipOf(event_->handle) : std::nullopt;
        if (!now) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("{0} is not in the project any more", say("the audio")) };
        for (const ThingRef& t : *events_)
            if (stateOf(*t, step_, true).step == step_) remember(*t);
        const bool as = (!change_.musical || now->musical == *change_.musical) && (!change_.bpm || sameTempo(now->bpm, *change_.bpm));
        return edit::Reading{ as ? edit::Result::Applied : edit::Result::DifferentValue, edit::Value{ textOf(*now, change_), {} }, {} };
    }

    std::optional<bool> there() override { return there_ = edit_->isDone().value_or(there_); }
    void undone() override { there_ = false; }
    edit::Check checkPutBack(bool) override { return there() == true ? goes() : nothingThere(); }
    edit::Progress putBack() override { return { edit::Progress::Status::Nothing, edit::undoBringsItBack() }; }
    std::optional<edit::Reading> readPutBack() override { return edit::Reading{ there() == false ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt, {} }; }

private:
    const ThingRef event_;
    const host::ClipChange change_;
    const int step_;
    const edit::Description shown_;
    const std::shared_ptr<std::vector<ThingRef>> events_;
    const std::shared_ptr<SongEdit> edit_;
    bool there_ = true;                 // as last seen
};

// What is there afterwards, for the client.
Json whatCame(Thing& event)
{
    const std::optional<host::AudioClip> clip = atHand(event) ? host::clipOf(event.handle) : std::nullopt;
    if (!clip) return Json::object();
    Json j = Json::object().set("musical_mode", clip->musical).set("file_seconds", rounded(clip->seconds, 1e3));
    if (clip->bpm > 0) j.set("bpm", rounded(clip->bpm, 1e2));
    if (clip->unit) j.set("signature", signatureText(*clip)).set("bars", clip->bars).set("beats", clip->beats);
    host::Bars bars;
    Json events = Json::array();
    int64_t all = 0, inParts = 0;
    for (const uint64_t id : host::eventsOfClip(event.handle)) {
        const std::optional<host::AudioEvent> e = host::readEvent(id);
        if (!e) continue;
        ++all;
        if (e->inPart) ++inParts;
        else if (events.items().size() < kMostTold) {
            const auto place = [&](double at) {
                const std::optional<host::Bar> bar = bars.around(at);
                return bar ? Json::array().push(bar->number).push(rounded(std::max(1.0, bar->beatAt(at)), 1e3)) : Json();
            };
            events.push(Json::object().set("event", host::eventId(id)).set("start", place(e->start)).set("end", place(e->end)).set("seconds", rounded(e->seconds(), 1e3)));
        }
    }
    j.set("counts_for", all);
    if (inParts) j.set("in_audio_parts", inParts);
    j.set("events", std::move(events));
    return j.set("about", "This belongs to the audio file in the project and counts for every audio event that shows it, on all tracks: \"counts_for\" says how many. In Cubase the switch is called Follow Tempo, in the Info Line and the Sample Editor.");
}

} // namespace

MadeStep audioClipSet(const Json& args, TaskDraft& draft)
{
    std::string missing = host::audioMissing();
    if (missing.empty()) missing = host::clipChangeMissing();
    if (!missing.empty() || !draft.song()) return noStep("unavailable", "The file of an audio event cannot be changed here: " + missing + '.');
    const Meant event = eventMeant(args["event"].str(), draft);
    if (!event.thing) return noStep(event.reason, event.why);
    const ThingRef& e = event.thing;
    if (e->audio->last().is.isPart) return noStep("wrong_kind", "This is an audio part, and it can hold several files. The user can turn it into audio events with Audio > Dissolve Part.");

    if (std::string why = lengthOpen(e->audio->last()); !why.empty()) return noStep("length_unknown", std::move(why));
    const host::AudioClip was = e->audio->clip;
    host::AudioClip now = was;
    host::ClipChange change;
    if (!args["musical_mode"].isNull()) {
        if (!args["musical_mode"].isBool()) return noStep("bad_step", "\"musical_mode\" is true or false.");
        now.musical = args["musical_mode"].boolOr(false);
        if (now.musical != was.musical) change.musical = now.musical;
    }
    if (!args["signature"].isNull()) {
        const std::string& text = args["signature"].str();
        int read = 0;
        if (sscanf_s(text.c_str(), "%d/%d%n", &now.beatsInBar, &now.unit, &read) != 2 || read != (int)text.size() || now.beatsInBar < 1 || now.beatsInBar > 64 || now.unit < 1 || now.unit > 64 || (now.unit & (now.unit - 1)))
            return noStep("bad_step", "\"signature\" is for example \"3/4\".");
        if (now.beatsInBar != was.beatsInBar || now.unit != was.unit) change.signature = { now.beatsInBar, now.unit };
    }
    const bool length = !args["bars"].isNull() || !args["beats"].isNull();
    if (length && !args["bpm"].isNull()) return noStep("bad_step", "Its tempo and its length in bars say the same: give \"bpm\", or \"bars\" and \"beats\".");
    if (length) {
        const int64_t bars = args["bars"].isNull() ? 0 : args["bars"].intOr(-1), beats = args["beats"].isNull() ? 0 : args["beats"].intOr(-1);
        if (!now.unit) now.beatsInBar = now.unit = 4;
        if (bars < 0 || bars > 9999 || beats < 0 || beats >= now.beatsInBar || bars + beats == 0)
            return noStep("bad_step", "\"bars\" and \"beats\" are the length of the whole file, for example 4 bars, or 1 bar and 2 beats. There are " + std::to_string(now.beatsInBar) + " beats in a bar of it.");
        now.bars = (int)bars, now.beats = (int)beats;
        now.bpm = was.seconds > 0 ? quartersIn(now.bars, now.beats, now) * 60 / was.seconds : 0;
    } else if (!args["bpm"].isNull()) now.bpm = args["bpm"].numberOr(0);
    if ((length || !args["bpm"].isNull()) && !(now.bpm >= kSlowest && now.bpm <= kFastest))
        return noStep("out_of_range", length ? "That long the file would have " + number(now.bpm) + " BPM. Cubase takes 20 to 500." : std::string("\"bpm\" is the tempo of the file, 20 to 500."));
    if (length && (now.bars != was.bars || now.beats != was.beats || change.signature)) change.length = { now.bars, now.beats };
    if (!args["bpm"].isNull() && !sameTempo(now.bpm, was.bpm)) change.bpm = now.bpm;
    if (args["musical_mode"].isNull() && args["signature"].isNull() && !length && args["bpm"].isNull())
        return noStep("bad_step", "It needs at least one of \"musical_mode\", \"bpm\", \"signature\", \"bars\" and \"beats\".");
    if (change.musical && now.musical && was.sliced) return noStep("sliced", "The file is cut into slices, and Cubase does not let such a file follow the tempo.");
    if (change.musical && now.musical && !(now.bpm > 0)) return noStep("no_tempo", "Cubase does not know the tempo of this file, and without one it cannot follow that of the project. Give \"bpm\" or its length in \"bars\" too.");
    if (!change.musical && !change.bpm && !change.signature && !change.length) return noStep("no_change", "The file is set that way already.");

    // All that show it are known from here on, so that later steps count with them as they are then.
    int64_t count = 0;
    if (atHand(*e))
        for (const uint64_t id : host::eventsOfClip(e->handle))
            if (const std::optional<host::AudioEvent> other = host::readEvent(id); other && other->inPart) ++count;
            else if (other) eventThing(id, draft);
    catchUpWithTempo(draft);
    edit::Description d;
    const std::vector<ThingRef> all = *draft.events;
    for (const ThingRef& t : all) {
        if (t->audio->deleted || t->audio->last().is.isPart || t->audio->clip.file != was.file || t->audio->clip.name != was.name) continue;
        ++count;
        t->audio->clip = now;
        for (const size_t s : needsFor(*t)) need(d.needs, s);
        if (now.musical != was.musical || (now.musical && !sameTempo(now.bpm, was.bpm))) {
            convert(nextState(t, draft), was, now, draft);
            followCrossfades(t, draft);
        }
        draft.touches(t);
    }
    d.noun = say("audio file");
    d.target = { was.name };
    d.title = say("Change the audio file {0}", was.name);
    d.old.text = textOf(was, change);
    d.wanted.text = textOf(now, change);
    d.note = say("For {0}", plural(count, say("audio event")));
    return { std::make_unique<ClipSetStep>(e, change, (int)draft.step, std::move(d), draft.events, draft.edit()), {},
             [e] { return atHand(*e) ? host::eventId(e->handle) : std::string(); }, {}, {}, {}, {}, [e] { return whatCame(*e); } };
}

} // namespace cunductor::requests
