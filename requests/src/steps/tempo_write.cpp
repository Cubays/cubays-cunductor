// {"kind":"tempo.set","bpm":174}: one tempo for the whole song. With "bar" from there up to the next change, with "bars" too that
// stretch, and then as before; "ramp": evenly up or down to it over those bars. "by":4 instead of "bpm": so much faster than now.
// {"kind":"tempo.write","points":[[9,1,120],[13,1,120,"ramp"],[17,1,90]]}: point by point; a shape says how it goes on to the next
// point. "from", "to" and "after" are as in automation.write, and so is "after" of tempo.set.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "../curve_values.h"
#include "cunductor/tempo.h"
#include "cunductor/texts.h"
#include "curve_args.h"
#include "event_tempo.h"
#include "lane_step.h"
#include "names.h"
#include "song_clock.h"

namespace cunductor::requests {
namespace {

using curves::kNear;
using host::TempoPoint;

std::string bpmNumber(double bpm)
{
    char text[32];
    snprintf(text, sizeof text, "%.3f", bpm);
    std::string s = text;
    s.erase(s.find_last_not_of('0') + 1);
    if (s.ends_with('.')) s.pop_back();
    return s;
}
std::string bpmText(double bpm) { return bpmNumber(bpm) + " BPM"; }
Json bpmJson(double bpm) { return std::round(bpm * 1000) / 1000; }

struct TempoLane {
    using State = host::Tempo;
    using Item = TempoPoint;
    static constexpr bool checksAll = false;

    static std::optional<State> read() { return host::readTempo(); }
    // While the Tempo track is off nobody hears its points.
    static std::vector<Item> items(const State& t) { return t.on ? t.points : std::vector<Item>(); }
    static double placeOf(const Item& p) { return p.at; }
    static bool same(const Item& a, const Item& b) { return plan::same(a, b); }
    static bool whole(const State& a, const State& b) { return a.on != b.on || (!a.on && !plan::sameBpm(a.fixed, b.fixed)); }

    static host::Outcome put(const State& t, const Span& at)
    {
        const std::optional<State> now = read();
        if (!now) return { false, say("the {0} cannot be read now", noun()) };
        if (!t.on && !now->on) return host::setFixedTempo(t.fixed);
        std::vector<Item> points;
        for (const Item& p : t.points)
            if (at.has(p.at)) points.push_back(p);
        host::Outcome o = host::writeTempo(at.from, at.to, points);
        if (o.ok && t.on != now->on) o = host::switchTempoTrack(t.on);
        if (o.ok && !t.on && !plan::sameBpm(t.fixed, now->fixed)) o = host::setFixedTempo(t.fixed);
        return o;
    }
    // From the left, the tempo at the start of the span too.
    static std::vector<Item> within(const State& t, const Span& at)
    {
        if (!t.on) return { { at.from, t.fixed } };
        std::vector<Item> out = { { at.from, plan::bpmAt(t.points, at.from) } };
        for (const Item& p : t.points)
            if (at.has(p.at) && p.at > at.from + kNear) out.push_back(p);
        return out;
    }
    static Words text(const State& t, const Span& at)
    {
        const std::vector<Item> all = within(t, at);
        std::vector<curves::Shown> shown;
        for (size_t i = 0; i < all.size(); ++i) shown.push_back({ bpmText(all[i].bpm), all[i].bpm, i + 1 == all.size() || !all[i + 1].ramp });
        return curves::inShort(shown);
    }
    static std::string record(const State& t, const Span& at)
    {
        host::Bars bars;
        const std::vector<Item> all = within(t, at);
        const std::optional<host::Song> song = host::readSong();
        const double to = song ? std::min(at.to, song->length) : at.to;
        const auto next = std::find_if(t.points.begin(), t.points.end(), [&](const Item& p) { return p.at > all.back().at + kNear; });
        const bool rampsOut = t.on && next != t.points.end() && next->ramp;
        Json points = Json::array();
        for (size_t i = 0; i < all.size(); ++i) {
            Json p = placeOf(all[i].at, bars).push(bpmJson(all[i].bpm));
            const bool ramps = i + 1 < all.size() ? all[i + 1].ramp : rampsOut;
            points.push(ramps ? p.push("ramp") : p);
        }
        return Json::object().set("from", placeOf(at.from, bars)).set("to", placeOf(to, bars)).set("points", std::move(points)).dump();
    }
    static Json placeOf(double at, host::Bars& bars) { return requests::placeOf(at, bars); }
    static Words noun() { return say("tempo"); }
    static Words nowIs(const Words& text) { return say("the {0} is {1} now", noun(), text); }
};

struct Asked {
    double from = 0, to = 0;
    std::vector<TempoPoint> points;
    bool stay = false, open = false;            // open: up to the next change
};

std::string cannot(const char* what)
{
    const std::string why = host::globalMissing();
    return std::string("The ") + what + " cannot be written here: " + (why.empty() ? "it cannot be read" : why) + '.';
}
std::string limits(const host::Tempo& t) { return "A tempo goes from " + bpmNumber(t.least) + " to " + bpmNumber(t.most) + " BPM."; }
bool inLimits(const host::Tempo& t, double bpm) { return bpm >= t.least && bpm <= t.most; }

// What plays now, as points.
std::vector<TempoPoint> heard(const host::Tempo& t) { return t.on ? t.points : std::vector<TempoPoint>{ { 0, t.fixed } }; }

class TempoStep final : public LaneStep<TempoLane> {
public:
    TempoStep(std::shared_ptr<LaneOfTask<TempoLane>> lane, edit::Description shown, TaskDraft& draft)
        : LaneStep(std::move(lane), std::move(shown), draft.edit()), step_((int)draft.step), events_(draft.events), edit_(draft.edit()) {}

    edit::Progress write() override
    {
        const edit::Progress p = LaneStep::write();
        if (p.status == edit::Progress::Status::Done) edit_->tempoWritten = true, seeWhereTheyAre(*events_, step_, true);
        return p;
    }
    edit::Progress putBack() override
    {
        const edit::Progress p = LaneStep::putBack();
        return p.status == edit::Progress::Status::Done ? progressOf(crossfadesBack(*events_, step_)) : p;
    }
    std::optional<edit::Reading> readPutBack() override
    {
        std::optional<edit::Reading> r = LaneStep::readPutBack();
        if (const Words missing = crossfadesMissing(*events_, step_); r && r->result == edit::Result::Applied && !missing.empty()) r->detail = say("{0} did not come back", missing);
        return r;
    }

private:
    const int step_;
    const std::shared_ptr<std::vector<ThingRef>> events_;
    const std::shared_ptr<SongEdit> edit_;
};

// Of what plans() has noted. The steps after it count with the tempo it leaves.
MadeStep made(const std::shared_ptr<LaneOfTask<TempoLane>>& lane, edit::Description d, TaskDraft& draft)
{
    playsIn(heard(lane->states.back()), draft);
    moveWithTempo(draft);
    return { std::make_unique<TempoStep>(lane, std::move(d), draft) };
}

MadeStep stepFor(const Asked& a, TaskDraft& draft)
{
    const auto lane = laneOf<TempoLane>(draft);
    const host::Tempo& now = lane->states.back();
    host::Tempo wanted = now;
    wanted.points = plan::tempo(heard(now), a.from, a.to, a.points, a.stay, draft.song()->length);
    wanted.on = true;
    if (const std::vector<TempoPoint> old = heard(now); std::equal(old.begin(), old.end(), wanted.points.begin(), wanted.points.end(), [](const auto& x, const auto& y) { return plan::same(x, y); }))
        return noStep("no_change", "The song has that tempo there already.");

    edit::Description d;
    d.noun = say("tempo");
    const Words range = rangeText(a.from, a.to, draft.bars, a.open);
    d.target = { say("Tempo"), range };
    d.title = say(texts::kPair, say("Tempo"), range);
    Span shown{ a.from, a.to };
    if (a.stay && !a.points.empty() && a.points.back().at > a.to - kNear) {         // up to the next change
        const std::vector<TempoPoint> old = heard(now);
        const auto next = std::find_if(old.begin(), old.end(), [&](const TempoPoint& p) { return p.at > a.to + kNear; });
        shown.to = next == old.end() ? plan::kWhole : next->at;
    }
    d.old.text = TempoLane::text(now, shown);
    d.wanted.text = TempoLane::text(wanted, shown);
    if (!now.on) d.note = say("Tempo track switched on");
    d.oldCurve = TempoLane::record(now, shown);
    d.newCurve = TempoLane::record(wanted, shown);
    if (!plans(*lane, std::move(wanted), d, draft)) return noStep("no_change", "The song has that tempo there already.");
    return made(lane, std::move(d), draft);
}

// The whole song in one tempo, or all of it so much faster.
MadeStep wholeSong(const std::function<double(double)>& to, bool one, TaskDraft& draft)
{
    const auto lane = laneOf<TempoLane>(draft);
    const host::Tempo& now = lane->states.back();
    host::Tempo wanted = now;
    if (!now.on) wanted.fixed = to(now.fixed);
    else {
        if (one) wanted.points.resize(1);
        for (TempoPoint& p : wanted.points) p.bpm = to(p.bpm);
    }
    for (const TempoPoint& p : heard(wanted))
        if (!inLimits(now, p.bpm)) return noStep("bad_value", limits(now));
    edit::Description d;
    d.noun = say("tempo");
    d.target = { say("Tempo") };
    d.old.text = TempoLane::text(now, {});
    d.wanted.text = TempoLane::text(wanted, {});
    const bool single = heard(now).size() == 1;
    d.title = single ? say("Tempo {0} to {1}", bpmNumber(heard(now)[0].bpm), d.wanted.text) : say("Tempo");
    if (!single) d.oldCurve = TempoLane::record(now, {}), d.newCurve = TempoLane::record(wanted, {});
    if (!plans(*lane, std::move(wanted), d, draft)) return noStep("no_change", "The song has that tempo already.");
    return made(lane, std::move(d), draft);
}

} // namespace

MadeStep tempoSet(const Json& args, TaskDraft& draft)
{
    const bool by = args["by"].isNumber();
    if (by == args["bpm"].isNumber()) return noStep("bad_step", "It needs \"bpm\", or \"by\" for so much faster or slower than now.");
    const double value = args[by ? "by" : "bpm"].numberOr(0);
    const auto to = [by, value](double old) { return by ? old + value : value; };
    const auto lane = laneOf<TempoLane>(draft);
    if (!lane || !draft.song()) return noStep("unavailable", cannot("tempo"));
    const host::Tempo& now = lane->states.back();
    const Json &bar = args["bar"], &bars = args["bars"], &ramp = args["ramp"], &after = args["after"];
    if (!after.isNull() && after.str() != "back" && after.str() != "stay") return noStep("bad_step", "\"after\" is \"back\" or \"stay\".");
    if (bar.isNull()) {
        if (!bars.isNull() || !args["beat"].isNull() || ramp.boolOr(false)) return noStep("bad_step", "It needs \"bar\", the one it begins in.");
        return wholeSong(to, !by, draft);
    }

    Asked a;
    if (const std::string why = readPlace(bar, args["beat"].isNull() ? Json(1) : args["beat"], draft.bars, a.from); !why.empty()) return noStep("out_of_range", why + '.');
    const double end = draft.song()->length;
    if (a.from >= end - host::kSamePlace) return noStep("out_of_range", "The project goes from bar " + std::to_string(draft.song()->firstBar) + " to bar " + std::to_string(draft.song()->lastBar) + '.');
    const std::vector<TempoPoint> old = heard(now);
    if (bars.isNull()) {
        if (ramp.boolOr(false)) return noStep("bad_step", "A ramp needs \"bars\", over how many of them it goes.");
        if (after.str() == "back") return noStep("bad_step", "Without \"bars\" the tempo stays up to the next change. For \"back\" give \"bars\".");
        a.open = a.stay = true;
        const auto next = std::find_if(old.begin(), old.end(), [&](const TempoPoint& p) { return p.at > a.from + kNear; });
        a.to = next == old.end() ? end : next->at;
        a.points = { { a.from, to(plan::bpmAt(old, a.from)) } };
        if (by && next != old.end() && next->ramp) {                    // the ramp goes on as much faster, up to a tick before that change
            a.stay = false;
            a.points.push_back({ next->at, to(next->bpm), true });
        }
    } else {
        const int64_t many = bars.intOr(0);
        if (many < 1 || many > 100000) return noStep("bad_step", "\"bars\" is how many, from 1.");
        const std::optional<host::Bar> first = draft.bars.around(a.from), last = first ? draft.bars.number(first->number + (int)many - 1) : std::nullopt;
        if (last) a.to = last->start + last->length + a.from - first->start;
        if (!last || a.to > end + host::kSamePlace)
            return noStep("out_of_range", "The project goes from bar " + std::to_string(draft.song()->firstBar) + " to bar " + std::to_string(draft.song()->lastBar) + '.');
        a.to = std::min(a.to, end);
        const bool changesThere = std::any_of(old.begin(), old.end(), [&](const TempoPoint& p) { return std::fabs(p.at - a.to) < kNear; });
        a.stay = after.isNull() ? ramp.boolOr(false) && !changesThere : after.str() == "stay";
        const double was = plan::bpmAt(old, a.from);
        if (ramp.boolOr(false)) a.points = { { a.from, was }, { a.to, to(was), true } };
        else {
            a.points = { { a.from, to(was) } };
            if (by) {
                for (const TempoPoint& p : old)
                    if (p.at > a.from + kNear && p.at < a.to - kNear) a.points.push_back({ p.at, to(p.bpm), p.ramp });
                const auto next = std::find_if(old.begin(), old.end(), [&](const TempoPoint& p) { return p.at > a.to - kNear; });
                if (next != old.end() && next->ramp) a.points.push_back({ a.to, to(plan::bpmAt(old, a.to)), true });
            }
        }
    }
    for (const TempoPoint& p : a.points)
        if (!inLimits(now, p.bpm)) return noStep("bad_value", limits(now));
    return stepFor(a, draft);
}

MadeStep tempoWrite(const Json& args, TaskDraft& draft)
{
    const auto lane = laneOf<TempoLane>(draft);
    if (!lane || !draft.song()) return noStep("unavailable", cannot("tempo"));
    const host::Tempo& now = lane->states.back();
    CurveArgs asked;
    const auto value = [&](const Json& j, double& out) {
        out = j.numberOr(0);
        return j.isNumber() && inLimits(now, out) ? std::string() : limits(now).erase(limits(now).size() - 1);
    };
    if (const std::string why = curveArgs(args, draft.bars, value, "step", asked); !why.empty()) return noStep("bad_point", why);
    const double end = draft.song()->length;
    if (asked.from < 0 || asked.to > end + host::kSamePlace) return noStep("bad_point", "A place lies outside the project, which goes from bar " + std::to_string(draft.song()->firstBar) + " to bar " + std::to_string(draft.song()->lastBar) + '.');
    const Json& after = args["after"];
    if (!after.isNull() && after.str() != "back" && after.str() != "stay") return noStep("bad_step", "\"after\" is \"back\" or \"stay\".");

    Asked a;
    a.from = asked.from;
    a.to = std::min(asked.to, end);
    for (size_t i = 0; i < asked.points.size(); ++i) {
        const host::CurvePoint& p = asked.points[i];
        if (p.go == host::Go::Curve) return noStep("bad_point", "A tempo goes on to the next point as \"step\" or \"ramp\".");
        a.points.push_back({ p.at, p.value, i > 0 && asked.points[i - 1].go == host::Go::Line });
    }
    const bool atEnd = !a.points.empty() && a.points.back().at > a.to - kNear;
    a.stay = after.isNull() ? !asked.toGiven || atEnd : after.str() == "stay";
    if (!a.points.empty() && asked.points.back().go == host::Go::Line) {
        if (atEnd || a.stay) return noStep("bad_point", "The last point has no next one to ramp to: give one more, or a \"to\" behind it, where the tempo from before is reached.");
        a.points.push_back({ a.to, plan::bpmAt(heard(now), a.to), true });
    }
    if (atEnd && !a.stay && !a.points.back().ramp) return noStep("bad_point", "The last point lies at \"to\", where the tempo is to be as before.");
    a.open = a.stay && atEnd && !asked.toGiven && a.points.size() == 1;
    return stepFor(a, draft);
}

} // namespace cunductor::requests
