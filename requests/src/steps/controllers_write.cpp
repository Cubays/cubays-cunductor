// {"kind":"controllers.write","part":"$line","controller":1,"points":[[5,1,0],[9,1,90]]}
// [bar, beat, value] with an optional shape; "controller" 0..127, "pitch_bend" or "aftertouch". The points replace what the
// part has of that controller from the first to the last of them, or from "from" to "to"; without points that is cleared.
#include <algorithm>
#include <cmath>

#include "cunductor/texts.h"
#include "../curve_math.h"
#include "../curve_values.h"
#include "cunductor/controllers.h"
#include "cunductor/song_part.h"
#include "curve_args.h"
#include "heard_in.h"
#include "list.h"
#include "names.h"

namespace cunductor::requests {
namespace {

using host::Controller;
using host::ControllerKind;
using host::CurvePoint;

struct Which {
    ControllerKind kind = ControllerKind::Cc;
    int number = 0, channel = 0;
    bool is(const Controller& c) const { return c.kind == kind && c.number == number && c.channel == channel; }
};
// The events of one controller of a part, counted from `start`.
std::vector<CurvePoint> laneOf(const std::vector<Controller>& all, const Which& which, double start)
{
    std::vector<CurvePoint> out;
    for (const Controller& c : all) {
        if (!which.is(c)) continue;
        out.push_back(c.point);
        out.back().at -= start;
    }
    return out;
}
std::vector<CurvePoint> between(const std::vector<CurvePoint>& lane, double from, double to)
{
    std::vector<CurvePoint> out;
    for (const CurvePoint& p : lane)
        if (p.at >= from - curves::kNear && p.at < to - curves::kNear) out.push_back(p);
    return out;
}
// Everything the part has, counted from its start.
std::vector<Controller> allOf(uint64_t part, double start)
{
    std::vector<Controller> out = host::controllersOf(part);
    for (Controller& c : out) c.point.at -= start;
    return out;
}
Words shown(const std::vector<CurvePoint>& points, ControllerKind kind)
{
    std::vector<curves::Shown> out;
    for (const CurvePoint& p : points) out.push_back({ curves::controllerText(kind, p.value), p.value, p.go == host::Go::Step });
    return curves::inShort(out);
}

class NewControllers final : public edit::Step {
public:
    NewControllers(ThingRef part, Which which, std::vector<CurvePoint> points, double from, double to, std::vector<host::Bar> used, std::vector<CurvePoint> seen,
                   edit::Description what, std::shared_ptr<SongEdit> edit)
        : part_(std::move(part)), which_(which), points_(std::move(points)), from_(from), to_(to), used_(std::move(used)), seen_(std::move(seen)), heard_(*part_),
          what_(std::move(what)), edit_(std::move(edit)) {}

    edit::Description describe() const override
    {
        edit::Description d = what_;
        d.warning = heard_.warning(say("the controllers will be heard"));
        return d;
    }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }

    edit::Check check() override
    {
        if (const Words why = edit_->cannot(); !why.empty()) return refuses(why);
        if (const Words other = otherBars(used_); !other.empty()) return changed(other);
        if (!part_->handle) return later();
        if (!atHand(*part_)) return changed(notFoundAgain(say("the part \"{0}\"", part_->name)));
        const std::optional<host::Part> p = host::readPart(part_->handle);
        if (!p) return refuses(say("{0} is not in the project any more", say("the part")));
        if (p->locked) return refuses(say("{0} is locked in Cubase", say("the part")));
        if (part_->made) return goes();
        if (const Words other = otherPart(*part_); !other.empty()) return changed(other);
        if (!curves::samePoints(laneOf(host::controllersOf(part_->handle), which_, p->start), seen_)) return changed(say("the controllers of the part were changed"));
        return heard_.asShown(*part_, *edit_) ? goes() : changed(otherCopies());
    }
    edit::Progress write() override
    {
        const double start = part_->start;
        const std::vector<CurvePoint> old = laneOf(host::controllersOf(part_->handle), which_, 0);
        // A range that reaches past the part keeps what comes behind it too.
        const std::optional<host::Song> song = host::readSong();
        const double end = song && to_ > part_->end + host::kSamePlace ? song->length : part_->end;
        const curves::LanePlan plan = curves::planLane(old, end, from_, to_, points_);
        std::vector<Controller> events;
        for (const CurvePoint& p : plan.write) events.push_back({ p, which_.kind, which_.number, which_.channel });
        const host::Outcome o = host::replaceControllers(part_->handle, which_.kind, which_.number, which_.channel, plan.from, plan.to, events);
        if (!o.ok) return { edit::Progress::Status::Nothing, o.why };
        lo_ = plan.from - start;
        hi_ = plan.to - start;
        std::vector<CurvePoint> was = old;
        for (CurvePoint& p : was) p.at -= start;
        before_ = between(was, lo_, hi_);
        left_ = between(laneOf(host::controllersOf(part_->handle), which_, start), lo_, hi_);
        placed_ = std::equal(left_.begin(), left_.end(), plan.write.begin(), plan.write.end(),
                             [start](const CurvePoint& there, const CurvePoint& asked) { return std::fabs(there.at + start - asked.at) < curves::kNear; });
        part_->wroteControllers = true;
        part_->controllersLeft = allOf(part_->handle, start);
        notePlaces(*part_, start);
        return { edit::Progress::Status::Done, {} };
    }
    std::optional<edit::Reading> readBack() override
    {
        if (!atHand(*part_)) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, notFoundAgain(say("the part")) };
        if (const auto now = lane(); now && placed_ && curves::samePoints(*now, left_)) return edit::Reading{ edit::Result::Applied, std::nullopt, {} };
        return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("the controllers cannot be read back as written") };
    }

    std::optional<bool> there() override
    {
        if (!atHand(*part_)) return std::nullopt;
        const auto now = lane();
        if (!now) return false;
        if (curves::samePoints(*now, left_)) return true;
        if (curves::samePoints(*now, before_)) return false;
        return std::nullopt;
    }

    edit::Check checkPutBack(bool over) override
    {
        if (!atHand(*part_)) return refuses(whyNotAtHand(*part_, say("the part")));
        const std::optional<host::Part> p = host::readPart(part_->handle);
        const auto now = p ? lane() : std::nullopt;
        if (!now || curves::samePoints(*now, before_)) return nothingThere();
        if (p->locked) return refuses(say("{0} is locked in Cubase", say("the part")));
        Since since;
        const bool his = !curves::samePoints(*now, left_);
        if (his) since.was(say("the controllers there were changed"));
        since.add(heard_.putBack(*part_, say("would change too")));
        const edit::Check c = since.check(over);
        if (!his) return c;
        return withHis(c, { now->empty() ? say("no points there") : shown(*now, which_.kind), {} }, [this, start = startNow(*part_, *p)] {
            host::Bars bars;
            return curveRecord(laneOf(host::controllersOf(part_->handle), which_, 0), start + lo_, start + hi_, bars, [this](double exact) { return controllerValue(which_.kind, exact); }).dump();
        });
    }
    edit::Progress putBack() override
    {
        const std::optional<host::Part> p = host::readPart(part_->handle);
        if (!p) return { edit::Progress::Status::Nothing, say("{0} is not in the project any more", say("the part")) };
        const double start = startNow(*part_, *p);
        std::vector<Controller> events;
        for (CurvePoint point : before_) {
            point.at += start;
            events.push_back({ point, which_.kind, which_.number, which_.channel });
        }
        return progressOf(host::replaceControllers(part_->handle, which_.kind, which_.number, which_.channel, start + lo_, start + hi_, events));
    }
    std::optional<edit::Reading> readPutBack() override
    {
        if (!atHand(*part_)) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, notFoundAgain(say("the part")) };
        const auto now = lane();
        return edit::Reading{ !now || curves::samePoints(*now, before_) ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt, {} };
    }

private:
    // What the part has now in the range this step wrote; none = the part is not there.
    std::optional<std::vector<CurvePoint>> lane() const
    {
        const std::optional<host::Part> p = host::readPart(part_->handle);
        if (!p) return std::nullopt;
        return between(laneOf(host::controllersOf(part_->handle), which_, startNow(*part_, *p)), lo_, hi_);
    }

    const ThingRef part_;
    const Which which_;
    const std::vector<CurvePoint> points_;      // in the project, as planned
    const double from_, to_;
    const std::vector<host::Bar> used_;
    const std::vector<CurvePoint> seen_;        // the lane when the window came up, from the start of the part
    const HeardIn heard_;
    const edit::Description what_;
    const std::shared_ptr<SongEdit> edit_;
    double lo_ = 0, hi_ = 0;                    // from the start of the part
    bool placed_ = false;                       // every event is where it was asked
    std::vector<CurvePoint> before_, left_;     // in that range
};

} // namespace

bool controllersAsLeft(const Thing& part)
{
    const std::optional<host::Part> p = host::readPart(part.handle);
    if (!p) return false;
    const std::vector<Controller> now = allOf(part.handle, p->start);
    return std::equal(now.begin(), now.end(), part.controllersLeft.begin(), part.controllersLeft.end(), [](const Controller& a, const Controller& b) {
        return a.kind == b.kind && a.number == b.number && a.channel == b.channel && curves::samePoints({ a.point }, { b.point });
    });
}

MadeStep controllersWrite(const Json& args, TaskDraft& draft)
{
    const std::string& in = args["part"].str();
    const Json& what = args["controller"];
    const int64_t cc = what.intOr(-1), channel = args["channel"].isNull() ? 0 : args["channel"].intOr(-1);
    Which which;
    if (what.str() == "pitch_bend") which.kind = ControllerKind::PitchBend;
    else if (what.str() == "aftertouch") which.kind = ControllerKind::Aftertouch;
    else if (cc >= 0 && cc <= 127) which.number = (int)cc;
    else return noStep("bad_step", "\"controller\" is a number from 0 to 127, \"pitch_bend\" or \"aftertouch\".");
    if (in.empty()) return noStep("bad_step", "It needs \"part\".");
    if (!args["channel"].isNull() && (channel < 1 || channel > 16)) return noStep("bad_step", "\"channel\" goes from 1 to 16.");
    if (!draft.song()) return noStep("unavailable", "Controllers cannot be written here: " + host::arrangeMissing() + '.');
    if (const std::string why = host::controllersMissing(); !why.empty()) return noStep("unavailable", "Controllers cannot be written here: " + why + '.');
    const Meant part = partMeant(in, draft);
    if (!part.thing) return noStep(part.reason, part.why);
    Thing::Plan& plan = planOf(*part.thing);

    const bool bend = which.kind == ControllerKind::PitchBend;
    const auto value = [bend](const Json& j, double& out) -> std::string {
        const double v = j.numberOr(1e9);
        if (bend) {
            if (!(v >= -100 && v <= 100)) return "pitch bend is in percent of the bend range, -100 to 100, 0 is no bend";
            out = curves::exactOfBend(v);
        } else {
            if (!j.isInt() || v < 0 || v > 127) return "it is a whole number from 0 to 127";
            out = curves::exactOfStep((int)v);
        }
        return {};
    };
    CurveArgs asked;
    const char* usual = which.kind == ControllerKind::Cc && curves::isSwitchController(which.number) ? "step" : "ramp";
    if (const std::string why = curveArgs(args, draft.bars, value, usual, asked); !why.empty()) return noStep("bad_point", why);
    if (asked.from < -host::kSamePlace || asked.to > draft.song()->length + host::kSamePlace) return noStep("bad_point", "A place lies outside the project.");
    const Words range = rangeText(asked.from, asked.to, draft.bars);
    const double from = asked.from, to = asked.to;

    // The channel of the part's notes, else the one the controller is on already.
    std::vector<Controller> now;
    double nowStart = plan.start;
    if (!part.thing->made) {
        const std::optional<host::Part> p = host::readPart(part.thing->handle);
        if (!p) return noStep("gone", "The part is not in the project any more.");
        now = host::controllersOf(part.thing->handle);
        nowStart = p->start;
    }
    if (channel) which.channel = (int)channel - 1;
    else {
        std::set<int> used;
        for (const host::Note& n : plan.notes) used.insert(n.channel);
        if (used.size() != 1) {
            used.clear();
            for (const Controller& c : now)
                if (c.kind == which.kind && c.number == which.number) used.insert(c.channel);
        }
        which.channel = used.size() == 1 ? *used.begin() : 0;
    }
    Words name = curves::controllerName(which.kind, which.number);
    if (which.channel) name = say("{0} (channel {1})", name, which.channel + 1);
    if (!draft.claim("controllers " + keyOf(part.thing) + ' ' + std::to_string((int)which.kind) + ' ' + std::to_string(which.number) + ' ' + std::to_string(which.channel)))
        return noStep("twice", "An earlier step of this task writes " + name + " of this part already: put all its points into one step.");

    const std::vector<CurvePoint> seen = laneOf(now, which, nowStart);
    std::vector<CurvePoint> old = between(seen, from - plan.start, to - plan.start + curves::kTick / 2);
    if (asked.points.empty() && old.empty()) {
        // A copy brings the controllers of the part it is made of, and those are not looked at here.
        if (part.thing->copied) return noStep("twice", "An earlier step of this task makes this part as a copy: clear its controllers in a second task.");
        return noStep("no_change", "The part has no " + name + " there.");
    }

    edit::Description d;
    d.noun = say("controller curve");
    d.target = { part.thing->track->label, part.thing->label, name };
    d.title = say("{0}, {1} in {2} on {3}", name, range, part.thing->label, part.thing->track->label);
    d.wanted.text = shown(asked.points, which.kind);
    d.old.text = shown(old, which.kind);
    const auto written = [&](double exact) { return controllerValue(which.kind, exact); };
    if (!part.thing->made) {
        std::vector<CurvePoint> was = seen;
        for (CurvePoint& p : was) p.at += nowStart;
        d.oldCurve = curveRecord(was, from, to, draft.bars, written).dump();
    }
    d.newCurve = curveRecord(asked.points, from, to, draft.bars, written).dump();
    if (asked.points.empty()) {
        d.action = edit::Action::Delete;
        d.wanted.text = say("cleared");
        d.noun = say("controller point");
        d.count = (int32_t)old.size();
        d.replaces = true;
    } else if (old.empty()) {
        d.action = edit::Action::Create;
    } else {
        d.replaces = d.overwrites = true;
        d.brief = d.wanted.text;
    }
    if (part.thing->made) d.needs = { part.thing->step };

    std::vector<host::Bar> bars;
    for (double at : { asked.from, asked.to })
        if (const std::optional<host::Bar> b = draft.bars.around(at)) bars.push_back(*b);
    // With its id in the result, old_curve can be written back later.
    const auto ids = [thing = part.thing]() -> Json { return atHand(*thing) ? Json::object().set("part", host::partId(thing->handle)) : Json::object(); };
    part.thing->rewritten = true;
    draft.touches(part.thing);
    return { std::make_unique<NewControllers>(part.thing, which, std::move(asked.points), from, to, std::move(bars), seen, std::move(d), draft.edit()), {}, {}, {}, {}, {}, {}, ids };
}

} // namespace cunductor::requests
