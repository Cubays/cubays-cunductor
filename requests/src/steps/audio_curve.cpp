// What is drawn in an audio event, each written as a whole:
// {"kind":"audio_curve.write","event":"a-..","points":[[9,1,"-oo"],[11,1,0,"slow_start"]]}: its volume curve, [] = none;
// {"kind":"audio_fade.shape","event":"a-..","fade":"out","points":[[0,1],[0.5,0.3],[1,0]],"way":"spline"}: the shape of a fade.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "../curve_math.h"
#include "cunductor/counted.h"
#include "cunductor/texts.h"
#include "curve_args.h"
#include "event_import.h"
#include "event_plan.h"
#include "event_step.h"
#include "list.h"

namespace cunductor::requests {
namespace {

constexpr double kLowest = -60, kHighest = 24;          // dB, Cubase's own ends of a volume curve

using Points = std::vector<host::CurvePoint>;

std::string decibelText(double db)
{
    char text[32];
    snprintf(text, sizeof text, "%.4g dB", std::round(db * 100) / 100 + 0.0);
    return db <= kLowest + 0.005 ? "-oo dB" : text;
}

class DrawStep final : public edit::Step {
public:
    using Write = std::function<host::Outcome(uint64_t event)>;
    using Read = std::function<std::optional<edit::Reading>(uint64_t event)>;       // none = it is not there
    DrawStep(ThingRef event, int step, edit::Description shown, std::shared_ptr<SongEdit> edit, Write write, Read read)
        : event_(std::move(event)), step_(step), shown_(std::move(shown)), edit_(std::move(edit)), write_(std::move(write)), read_(std::move(read)) {}

    edit::Description describe() const override { return shown_; }
    std::shared_ptr<edit::Batch> batch() const override { return edit_; }
    Words onlyByUndo() override { return edit::undoBringsItBack(); }

    edit::Check check() override { return ready(*event_, *edit_); }
    edit::Progress write() override
    {
        const host::Outcome o = write_(event_->handle);
        if (o.ok) arrive(*event_, step_, true);
        return progressOf(o);
    }
    std::optional<edit::Reading> readBack() override
    {
        std::optional<edit::Reading> now = atHand(*event_) ? read_(event_->handle) : std::nullopt;
        if (!now) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, say("{0} is not in the project any more", say("the audio")) };
        if (stateOf(*event_, step_, true).step == step_) remember(*event_);
        return now;
    }

    std::optional<bool> there() override { return there_ = edit_->isDone().value_or(there_); }
    void undone() override { there_ = false; }
    edit::Check checkPutBack(bool) override { return there() == true ? goes() : nothingThere(); }
    edit::Progress putBack() override { return { edit::Progress::Status::Nothing, edit::undoBringsItBack() }; }
    std::optional<edit::Reading> readPutBack() override { return edit::Reading{ there() == false ? edit::Result::Applied : edit::Result::NotConfirmed, std::nullopt, {} }; }

private:
    const ThingRef event_;
    const int step_;
    const edit::Description shown_;
    const std::shared_ptr<SongEdit> edit_;
    const Write write_;
    const Read read_;
    bool there_ = true;                 // as last seen
};

std::optional<ThingRef> soundEvent(const Json& args, TaskDraft& draft, MadeStep& no)
{
    std::string missing = host::audioMissing();
    if (missing.empty()) missing = host::drawingMissing();
    if (!missing.empty() || !draft.song()) return no = noStep("unavailable", "Nothing can be drawn in an audio event here: " + missing + '.'), std::nullopt;
    const Meant event = eventMeant(args["event"].str(), draft);
    if (!event.thing) return no = noStep(event.reason, event.why), std::nullopt;
    if (const std::string why = whyNot(*event.thing); !why.empty()) return no = noStep("locked", why), std::nullopt;
    if (event.thing->audio->last().is.isPart) return no = noStep("wrong_kind", "This is an audio part. A volume curve and fades belong to the audio events in it."), std::nullopt;
    return event.thing;
}

MadeStep drawStep(const ThingRef& e, edit::Description d, TaskDraft& draft, DrawStep::Write write, DrawStep::Read read)
{
    const Audio::State& is = e->audio->last();
    for (const size_t s : needsFor(*e)) need(d.needs, s);
    d.target = { is.track->label, e->label };
    draft.touches(e);
    return { std::make_unique<DrawStep>(e, (int)draft.step, std::move(d), draft.edit(), std::move(write), std::move(read)), {},
             [e] { return atHand(*e) ? host::eventId(e->handle) : std::string(); } };
}

Words volumeText(const Points& points)
{
    if (points.empty()) return say("no volume curve");
    std::vector<curves::Shown> all;
    for (const host::CurvePoint& p : points) all.push_back({ decibelText(p.value), p.value, p.go == host::Go::Step });
    return curves::inShort(all);
}
Words shapeText(const host::FadeShape& s) { return plural((int64_t)s.points.size(), say("point")); }

bool same(const Points& a, const Points& b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const host::CurvePoint& p, const host::CurvePoint& q) {
        return std::fabs(p.at - q.at) < curves::kNear && std::fabs(p.value - q.value) < 0.01 && p.go == q.go;
    });
}
bool same(const host::FadeShape& a, const host::FadeShape& b)
{
    return a.way == b.way && std::equal(a.points.begin(), a.points.end(), b.points.begin(), b.points.end(),
                                        [](const auto& p, const auto& q) { return std::fabs(p.first - q.first) < 1e-4 && std::fabs(p.second - q.second) < 1e-4; });
}

} // namespace

MadeStep audioCurveWrite(const Json& args, TaskDraft& draft)
{
    MadeStep no;
    const std::optional<ThingRef> meant = soundEvent(args, draft, no);
    if (!meant) return no;
    const ThingRef e = *meant;
    CurveArgs want;
    if (!args["points"].isArray() || !args["points"].items().empty()) {
        const auto value = [](const Json& j, double& out) -> std::string {
            const std::optional<double> v = decibels(j);
            if (!v || (*v != host::kSilence && !(*v >= kLowest && *v <= kHighest))) return "it is in dB, from -60 to 24, or \"-oo\"";
            return out = std::max(*v, kLowest), std::string();
        };
        if (const std::string why = curveArgs(args, draft.bars, value, "ramp", want); !why.empty()) return noStep("bad_step", why);
    }
    if (std::string why = want.points.empty() ? std::string() : lengthOpen(e->audio->last()); !why.empty()) return noStep("length_unknown", std::move(why));
    const host::AudioEvent& is = e->audio->last().is;
    if (!want.points.empty() && (want.points.front().at < is.start - host::kSamePlace || want.points.back().at > is.end + host::kSamePlace))
        return noStep("out_of_range", "A point lies outside of the audio event. The bars are those of the project.");
    const Points was = e->handle ? host::volumeCurveOf(e->handle) : Points();
    if (want.points.empty() && !is.volumeCurve) return noStep("no_change", "No volume curve is drawn in it.");

    nextState(e, draft).is.volumeCurve = !want.points.empty();
    edit::Description d;
    d.noun = say("volume curve");
    d.title = want.points.empty() ? say("Remove the volume curve of {0} on {1}", e->label, e->audio->last().track->label) : say("Draw the volume curve of {0} on {1}", e->label, e->audio->last().track->label);
    d.old.text = volumeText(was);
    d.wanted.text = volumeText(want.points);
    return drawStep(e, std::move(d), draft, [points = want.points](uint64_t event) { return host::drawVolumeCurve(event, points); },
                    [points = want.points](uint64_t event) -> std::optional<edit::Reading> {
                        const Points now = host::volumeCurveOf(event);
                        return edit::Reading{ same(now, points) ? edit::Result::Applied : edit::Result::DifferentValue, edit::Value{ volumeText(now), {} }, {} };
                    });
}

MadeStep audioFadeShape(const Json& args, TaskDraft& draft)
{
    MadeStep no;
    const std::optional<ThingRef> meant = soundEvent(args, draft, no);
    if (!meant) return no;
    const ThingRef e = *meant;
    const std::string& fade = args["fade"].str();
    if (fade != "in" && fade != "out") return noStep("bad_step", "\"fade\" is \"in\" or \"out\".");
    const bool in = fade == "in";
    host::FadeShape want;
    const std::string way = args["way"].isNull() ? "lines" : args["way"].str();
    want.way = way == "lines" ? host::FadeShape::Way::Lines : way == "spline" ? host::FadeShape::Way::Spline : way == "damped" ? host::FadeShape::Way::Damped : host::FadeShape::Way::Other;
    if (want.way == host::FadeShape::Way::Other) return noStep("bad_step", "\"way\" is \"lines\", \"spline\" or \"damped\".");
    for (const Json& p : args["points"].items()) {
        const std::vector<Json>& v = p.items();
        const double x = v.size() == 2 ? v[0].numberOr(-1) : -1, y = v.size() == 2 ? v[1].numberOr(-1) : -1;
        if (!(x >= 0 && x <= 1 && y >= 0 && y <= 1) || (!want.points.empty() && x < want.points.back().first + 1e-6)) return noStep("bad_step", "\"points\" are [x, y], both from 0 to 1, x rising.");
        want.points.emplace_back(x, y);
    }
    if (want.points.size() < 2 || want.points.front().first != 0 || want.points.back().first != 1) return noStep("bad_step", "The first of the \"points\" is at x 0, the last one at x 1.");
    const host::AudioEvent& is = e->audio->last().is;
    if (!((in ? is.fadeIn : is.fadeOut) > 0)) return noStep("no_fade", std::string("It has no fade ") + fade + ". Give it one before, with audio.change and \"fade_" + fade + "\".");
    const std::optional<host::FadeShape> was = e->handle ? host::fadeShapeOf(e->handle, in) : std::nullopt;

    nextState(e, draft);
    edit::Description d;
    d.noun = in ? say("fade in") : say("fade out");
    d.title = in ? say("Shape the fade in of {0} on {1}", e->label, e->audio->last().track->label) : say("Shape the fade out of {0} on {1}", e->label, e->audio->last().track->label);
    if (was) d.old.text = shapeText(*was);
    d.wanted.text = shapeText(want);
    return drawStep(e, std::move(d), draft, [want, in](uint64_t event) { return host::shapeFade(event, in, want); },
                    [want, in](uint64_t event) -> std::optional<edit::Reading> {
                        const std::optional<host::FadeShape> now = host::fadeShapeOf(event, in);
                        if (!now) return std::nullopt;
                        return edit::Reading{ same(*now, want) ? edit::Result::Applied : edit::Result::DifferentValue, edit::Value{ shapeText(*now), {} }, {} };
                    });
}

} // namespace cunductor::requests
