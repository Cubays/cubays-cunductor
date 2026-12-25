// {"kind":"audio.process","events":["a-..","$copy"],"processes":[{"do":"reverse"},{"do":"normalize","db":-1}]}: Cubase's Direct Offline
// Processing, each event with all of them; {"kind":"audio.unprocess","events":["a-.."],"processes":[2]}: some, or all, off its list again.
// Cubase computes by itself, with a row of its own in the Edit History.
#include <algorithm>
#include <cmath>

#include "../processes.h"
#include "cunductor/clean_text.h"
#include "cunductor/counted.h"
#include "cunductor/edit_history.h"
#include "cunductor/host.h"
#include "cunductor/texts.h"
#include "cunductor/transport.h"
#include "event_import.h"
#include "event_plan.h"
#include "event_step.h"
#include "list.h"
#include "names.h"
#include "song_clock.h"

namespace cunductor::requests {
namespace {

using Process = host::SoundProcess;
using Processes = std::vector<Process>;
using Status = edit::Progress::Status;

constexpr size_t kMostProcesses = 32;       // the core takes in one go
constexpr size_t kNamed = 3;                // events in one line

struct Wanted {
    std::vector<ThingRef> events;
    Processes run;                          // audio.process ...
    std::vector<int> drop;                  // ... or audio.unprocess: places in the list, from 0
    std::vector<Processes> listed;          // ... of each event, as he and the client read it
};

struct Found {
    std::vector<ThingRef> events;
    std::vector<bool> alone;                // it had a sound of its own already
};

Json placeOf(double at, host::Bars& bars)
{
    const std::optional<host::Bar> bar = bars.around(at);
    return bar ? Json::array().push(bar->number).push(std::round(std::max(1.0, bar->beatAt(at)) * 1e3) / 1e3) : Json();
}

Json whatCame(const Found& found)
{
    host::Bars bars;
    Json all = Json::array();
    bool any = false;
    for (size_t i = 0; i < found.events.size() && i < found.alone.size(); ++i) {
        const std::optional<host::AudioEvent> now = readNow(*found.events[i]);
        if (!now) continue;
        Json j = Json::object().set("event", host::eventId(now->id)).set("start", placeOf(now->start, bars)).set("end", placeOf(now->end, bars)).set("processes", processList(host::processesOf(now->id)));
        if (!found.alone[i]) j.set("new_version", true), any = true;
        all.push(std::move(j));
    }
    if (all.items().empty()) return Json::object();
    Json j = Json::object().set("events", std::move(all));
    if (any) j.set("about", "\"new_version\": other audio events showed the same sound. Only this one was processed, on a version of its own, and the others are as they were.");
    return j;
}

bool alike(const Processes& a, const Processes& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const Process& p, const Process& q) { return same(p, q); });
}
Processes without(const Processes& list, const std::vector<int>& drop)
{
    Processes left;
    for (size_t i = 0; i < list.size(); ++i)
        if (std::find(drop.begin(), drop.end(), (int)i) == drop.end()) left.push_back(list[i]);
    return left;
}

class ProcessStep final : public edit::Step {
public:
    ProcessStep(Wanted what, int step, edit::Description shown, std::shared_ptr<Found> found, std::shared_ptr<SongEdit> edit)
        : what_(std::move(what)), step_(step), shown_(std::move(shown)), found_(std::move(found)), edit_(std::move(edit)) {}

    edit::Description describe() const override { return shown_; }
    edit::Limits limits() const override { return { 100, 60 * 60 * 1000 }; }    // an hour of audio takes minutes

    edit::Check check() override
    {
        if (const auto now = host::readTransport(); now && now->recording) return refuses(say("Cubase is recording"));
        edit::Check all = goes();
        for (size_t i = 0; i < what_.events.size(); ++i) {
            const edit::Check c = ready(*what_.events[i], *edit_);
            if (c.verdict == edit::Check::Verdict::Refuse) return c;
            if (c.verdict == edit::Check::Verdict::Later) all = c;
            else if (!what_.drop.empty() && !alike(host::processesOf(what_.events[i]->handle), what_.listed[i])) return changed(say("the audio was changed"));
        }
        return all;
    }
    edit::Progress write() override
    {
        std::vector<uint64_t> events;
        found_->alone.clear();
        then_.clear();
        for (const ThingRef& e : what_.events) {
            events.push_back(e->handle);
            found_->alone.push_back(host::eventsOfClip(e->handle).size() < 2);
            then_.push_back(without(host::processesOf(e->handle), what_.drop));
            then_.back().insert(then_.back().end(), what_.run.begin(), what_.run.end());
        }
        const std::string title = panel::cleanText(shown_.title.shown(), kMaxTitle);
        const host::Outcome o = what_.run.empty() ? host::unprocess(events, what_.drop, title) : host::process(events, what_.run, title);
        if (!o.ok) return { o.later ? Status::NotNow : Status::Nothing, o.why };
        return { Status::Working, computing() };
    }
    edit::Progress resume() override
    {
        const std::optional<host::Outcome> o = host::processesDone(row_);
        if (!o) return { Status::Working, computing() };
        if (!o->ok && !o->left) return { Status::Nothing, o->why };
        visit_ = host::visit();
        there_ = true;
        for (const ThingRef& e : what_.events) arrive(*e, step_, true);
        return { Status::Done, {} };
    }
    uint64_t row() override { return row_; }
    std::optional<edit::Reading> readBack() override
    {
        bool as = true;
        Words reached;
        for (size_t i = 0; i < what_.events.size(); ++i) {
            Thing& e = *what_.events[i];
            const std::optional<host::AudioEvent> now = readNow(e);
            if (!now) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("{0} is not in the project any more", say("the audio")) };
            // The length Cubase gave it.
            Audio::State& is = e.audio->states[e.audio->at];
            const host::AudioEvent planned = std::exchange(is.is, *now);
            is.is.crossedBefore = planned.crossedBefore, is.is.crossedAfter = planned.crossedAfter;
            remember(e);
            const Processes all = host::processesOf(now->id);
            as &= alike(all, then_[i]) && std::none_of(all.begin(), all.end(), [](const Process& p) { return p.notDone; });
            if (!i) reached = textOf(all);
        }
        if (reached.empty()) reached = say("not processed");
        return edit::Reading{ as ? edit::Result::Applied : edit::Result::DifferentValue, edit::Value{ reached, {} }, {} };
    }

    std::optional<bool> there() override
    {
        if (row_ && visit_ == host::visit()) {
            const std::vector<host::HistoryRow> rows = host::historyRows();
            const auto ours = std::find_if(rows.begin(), rows.end(), [&](const host::HistoryRow& r) { return r.id == row_; });
            if (!rows.empty()) there_ = ours != rows.end() && ours->done;
        }
        return there_;
    }
    void undone() override { there_ = false; }
    edit::Check checkPutBack(bool) override { return there() == true ? goes() : nothingThere(); }
    edit::Progress putBack() override { return { Status::Nothing, edit::undoBringsItBack() }; }
    std::optional<edit::Reading> readPutBack() override { return edit::Reading{ there() == false ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt, {} }; }

private:
    static constexpr size_t kMaxTitle = 120;        // characters, as SongEdit has them
    static Words computing() { return say("Cubase is computing"); }

    const Wanted what_;
    std::vector<Processes> then_;           // the lists as they are to be
    const int step_;
    const edit::Description shown_;
    const std::shared_ptr<Found> found_;
    const std::shared_ptr<SongEdit> edit_;
    uint64_t row_ = 0, visit_ = 0;
    bool there_ = false;                    // as last seen
};

// What an earlier step of the task leaves in the list; the project does not have it yet.
struct Lists {
    std::map<std::string, Processes> all;
    Processes& of(const ThingRef& e)
    {
        const auto [at, isNew] = all.try_emplace(keyOf(e));
        if (isNew && e->handle) at->second = host::processesOf(e->handle);
        return at->second;
    }
};

// The event is `times` as long as before, in the time it has: a clip in Musical Mode has more bars then.
void becomes(Audio::State& s, double times, TaskDraft& draft)
{
    host::AudioEvent& e = s.is;
    if (e.musical) {
        e.end = e.start + (e.end - e.start) * times;
        e.endSeconds = secondsAt(e.end, draft).value_or(e.startSeconds + e.seconds() * times);
    } else {
        e.endSeconds = e.startSeconds + e.seconds() * times;
        e.end = placeAt(e.endSeconds, draft).value_or(e.end);
    }
    e.fadeIn = std::min(e.fadeIn, e.seconds());
    e.fadeOut = std::min(e.fadeOut, e.seconds() - e.fadeIn);
    s.linearAt.reset();
}

std::optional<MadeStep> readEvents(const Json& args, TaskDraft& draft, std::vector<ThingRef>& events)
{
    if (const std::string why = host::processesMissing(); !why.empty() || !draft.song()) return noStep("unavailable", "Audio cannot be processed here: " + why + '.');
    for (const Json& j : args["events"].items()) {
        const Meant event = eventMeant(j.str(), draft);
        if (!event.thing) return noStep(event.reason, event.why);
        if (const std::string why = whyNot(*event.thing); !why.empty()) return noStep("locked", why);
        if (event.thing->audio->last().is.isPart) return noStep("wrong_kind", "This is an audio part, and only audio events can be processed. The user can turn it into audio events with Audio > Dissolve Part.");
        if (std::find(events.begin(), events.end(), event.thing) != events.end()) return noStep("twice", "The same audio event is in \"events\" twice.");
        events.push_back(event.thing);
    }
    if (events.empty()) return noStep("bad_step", "It needs \"events\", the ids of the audio events.");
    return std::nullopt;
}

MadeStep processStep(Wanted what, const Words& one, const Words& several, edit::Description d, TaskDraft& draft)
{
    d.noun = say("audio event");
    d.count = (int32_t)what.events.size();
    const ThingRef& first = what.events[0];
    const ThingRef& track = first->audio->last().track;
    d.title = what.events.size() == 1 ? one : several;
    d.target = what.events.size() == 1 ? std::vector<Words>{ track->label, first->label } : std::vector<Words>{ plural((int64_t)what.events.size(), d.noun) };
    for (edit::Value* v : { &d.old, &d.wanted })
        if (v->text.empty() && what.events.size() == 1) v->text = say("not processed");
    for (const ThingRef& e : what.events) {
        for (const size_t s : needsToRemake(*e))
            if (s != draft.step) need(d.needs, s);
        nextState(e, draft);
        e->audio->root = draft.step;            // it is not in the edit of the other steps: what comes later in the task is written after it
        draft.touches(e);
    }
    auto found = std::make_shared<Found>();
    found->events = what.events;
    return { std::make_unique<ProcessStep>(std::move(what), (int)draft.step, std::move(d), found, draft.edit()), {},
             [first] { return atHand(*first) ? host::eventId(first->handle) : std::string(); }, {}, {}, {}, {}, [found] { return whatCame(*found); } };
}

} // namespace

MadeStep audioProcess(const Json& args, TaskDraft& draft)
{
    Wanted what;
    if (std::optional<MadeStep> no = readEvents(args, draft, what.events)) return std::move(*no);
    double times = 1;                           // so many times as long
    bool resamples = false;
    for (const Json& j : args["processes"].items()) {
        Process p;
        if (const std::string why = processOf(j, p); !why.empty()) return noStep("bad_step", why);
        if (!p.algorithm.empty()) {
            const std::vector<std::string>& all = host::stretchAlgorithms();
            if (std::find(all.begin(), all.end(), p.algorithm) == all.end()) {
                MadeStep no = noStep("no_such_algorithm", "Cubase has no algorithm \"" + p.algorithm + "\".");
                no.choices = Json::array();
                for (const std::string& a : all) no.choices.push(Json::array().push(a));
                return no;
            }
        }
        if (p.kind == Process::Kind::TimeStretch) times *= p.value;
        resamples |= p.kind == Process::Kind::Resample;
        what.run.push_back(std::move(p));
    }
    if (what.run.empty() || what.run.size() > kMostProcesses) return noStep("bad_step", "It needs \"processes\", 1 to " + std::to_string(kMostProcesses) + " of them, done one after the other.");
    for (const ThingRef& e : what.events)
        if (std::string why = times != 1 ? lengthOpen(e->audio->last()) : std::string(); !why.empty()) return noStep("length_unknown", std::move(why));
    for (const ThingRef& e : what.events)
        if (resamples && e->audio->last().is.musical)
            return noStep("musical_mode", "Its file is in Musical Mode, and Cubase does not resample such a sound. It is switched off with {\"kind\":\"audio_clip.set\",\"event\":...,\"musical_mode\":false}, for every audio event of that file.");

    edit::Description d;
    Lists& lists = *draft.shared<Lists>();
    for (const ThingRef& e : what.events) {
        Processes& list = lists.of(e);
        if (what.events.size() == 1) d.old.text = textOf(list);
        list.insert(list.end(), what.run.begin(), what.run.end());
        if (times != 1) becomes(nextState(e, draft), times, draft);
    }
    d.wanted.text = textOf(what.events.size() == 1 ? lists.of(what.events[0]) : what.run);
    d.brief = textOf(what.run);
    const ThingRef& e = what.events[0];
    const Words one = say("Process audio {0} on {1}", e->label, e->audio->last().track->label), several = say("Process {0}", plural((int64_t)what.events.size(), say("audio event")));
    return processStep(std::move(what), one, several, std::move(d), draft);
}

MadeStep audioUnprocess(const Json& args, TaskDraft& draft)
{
    Wanted what;
    if (std::optional<MadeStep> no = readEvents(args, draft, what.events)) return std::move(*no);
    Lists& lists = *draft.shared<Lists>();
    const size_t count = lists.of(what.events[0]).size();
    for (const ThingRef& e : what.events) {
        const size_t n = lists.of(e).size();
        if (e->made) return noStep("made_here", "This task makes \"" + e->name + "\" itself, so its list is not known yet: take the processes off in a second task.");
        if (!n) return noStep("no_change", "No process is in the list of \"" + e->name + "\".");
        if (args["processes"].isNull() && n != count) return noStep("bad_step", "They have a different number of processes: give \"processes\", or take a step for each.");
    }
    for (const Json& j : args["processes"].items()) {
        const int64_t at = j.intOr(0);
        for (const ThingRef& e : what.events)
            if (at < 1 || at > (int64_t)lists.of(e).size()) return noStep("out_of_range", "\"" + e->name + "\" has " + std::to_string(lists.of(e).size()) + " process(es) in its list, counted from 1.");
        if (std::find(what.drop.begin(), what.drop.end(), (int)at - 1) != what.drop.end()) return noStep("twice", "The same process is in \"processes\" twice.");
        what.drop.push_back((int)at - 1);
    }
    if (args["processes"].isNull())
        for (size_t i = 0; i < count; ++i) what.drop.push_back((int)i);
    if (what.drop.empty()) return noStep("bad_step", "\"processes\" are the places in the list, from 1; left out: all.");

    edit::Description d;
    std::vector<Words> gone;
    bool all = true;
    for (const ThingRef& e : what.events) {
        Processes& list = lists.of(e);
        if (what.events.size() == 1) d.old.text = textOf(list);
        double times = 1;
        Processes off;
        for (const int i : what.drop) off.push_back(list[(size_t)i]);
        gone.push_back(say("{0}: {1}", e->label, textOf(off)));
        for (const int i : what.drop)
            if (list[(size_t)i].kind == Process::Kind::TimeStretch && !list[(size_t)i].off) times /= list[(size_t)i].value;
        what.listed.push_back(list);
        list = without(list, what.drop);
        all &= list.empty();
        if (times != 1) becomes(nextState(e, draft), times, draft);
    }
    if (what.events.size() == 1) d.wanted.text = textOf(lists.of(what.events[0]));
    else {
        d.old.text = listOf(gone, kNamed);
        if (all) d.wanted.text = say("not processed");
    }
    const ThingRef& e = what.events[0];
    const Words one = say("Remove processing from {0} on {1}", e->label, e->audio->last().track->label), several = say("Remove processing from {0}", plural((int64_t)what.events.size(), say("audio event")));
    return processStep(std::move(what), one, several, std::move(d), draft);
}

} // namespace cunductor::requests
