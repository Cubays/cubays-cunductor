#include "parameter_step.h"

#include "cunductor/texts.h"
#include "cunductor/host.h"
#include "cunductor/param_step.h"
#include "curve_read.h"
#include "under_curve.h"

namespace cunductor::requests {
namespace {

// The Target of each call is the one this was made for: `place` says the same with everything Cubays needs.
class Cubase final : public edit::ParamHost {
public:
    explicit Cubase(const host::ParameterPlace& p) : place(p) {}

    edit::Observation observe(const edit::Target&) override
    {
        const host::ParameterState s = host::readParameter(place);
        edit::Observation o;
        o.project = host::project();
        o.selectedTrack = host::selectedTrack();
        o.plugin = s.there ? place.plugin : 0;
        o.generation = s.generation;
        o.readable = s.value.has_value();
        o.value = s.value.value_or(0);
        o.text = s.text;
        // What cannot be told counts as the answer that keeps us from writing.
        o.writeAutomation = s.automationWrite.value_or(true);
        o.modulated = s.modulated.value_or(true);
        o.readAutomation = s.automationRead.value_or(true);
        o.held = s.held;
        host::CurveTarget curve;
        curve.kind = host::CurveKind::Parameter;
        curve.device = place.plugin;
        curve.param = place.param;
        const Curve moved = s.there ? curveAt(curve) : Curve::No;
        o.curve = moved == Curve::Moves ? edit::Observation::Curve::Moves : moved == Curve::Rests ? edit::Observation::Curve::Rests : edit::Observation::Curve::No;
        return o;
    }
    std::string valueText(const edit::Target&, double v) override { return host::parameterText(place, v); }

    void resetMergeWindow() override { host::resetMergeWindow(); }
    void beginEdit(const edit::Target&) override { failed = !host::beginEdit(place); }
    void performEdit(const edit::Target&, double v) override
    {
        if (!failed) failed = !host::performEdit(place, v);
    }
    void endEdit(const edit::Target&) override
    {
        if (!host::endEdit(place)) failed = true;
    }

    host::ParameterPlace place;
    bool failed = false;            // in the last edit
};

Words failure() { return say("the plug-in failed while it was being changed"); }

class ParameterStep final : public edit::Step {
public:
    ParameterStep(const host::ParameterPlace& p, edit::ParamRequest r) : cubase_(p), step_(cubase_, std::move(r)), visit_(host::visit()) {}

    edit::Description describe() const override { return step_.describe(); }
    edit::Limits limits() const override { return step_.limits(); }
    edit::Check check() override
    {
        if (!atHand()) return kOther;
        const edit::Check c = step_.check();
        // He read "insert 3": after a move that may be another plug-in of the same name.
        if (c.verdict == edit::Check::Verdict::Go && !host::inItsSeat(cubase_.place)) return kOther;
        if (c.verdict == edit::Check::Verdict::Go && curveMoves({ host::CurveKind::Parameter, 0, cubase_.place.plugin, 0, cubase_.place.param }))
            return { edit::Check::Verdict::Refuse, edit::Refusal::StepRefused, say("a curve moves this parameter now") };
        return c;
    }
    edit::Progress write() override { return step_.write(); }
    std::optional<edit::Reading> readBack() override
    {
        atHand();
        return afterEdit(step_.readBack());
    }
    // Nothing more is written into a plug-in that has just failed.
    edit::Check checkPutBack(bool over) override
    {
        if (cubase_.failed) return { edit::Check::Verdict::Refuse, edit::Refusal::StepRefused, failure() };
        if (!atHand()) return kOther;
        const edit::Check c = step_.checkPutBack(over);
        return c.refusal == edit::Refusal::ParameterChanged && saysTheSame() ? step_.checkPutBack(over) : c;
    }
    edit::Progress putBack() override { return step_.putBack(); }
    std::optional<edit::Reading> readPutBack() override
    {
        atHand();
        return afterEdit(step_.readPutBack());
    }

private:
    inline static const edit::Check kOther{ edit::Check::Verdict::Refuse, edit::Refusal::PluginReplaced, {} };

    // After the project was away the parameter is looked up again.
    bool atHand()
    {
        const uint64_t now = host::visit();
        if (visit_ != now && host::findAgain(cubase_.place)) {
            step_.foundAgain(cubase_.place.track, cubase_.place.generation);
            visit_ = now;
        }
        return visit_ == now;
    }
    // A plug-in that was loaded again, or came back with its track, counts its parameters anew. What he read is still true where the
    // parameter has its name and both values have their texts.
    bool saysTheSame()
    {
        const edit::Description what = step_.describe();
        const auto same = [&](const edit::Value& v) { return v.normalized && Words(host::parameterText(cubase_.place, *v.normalized)) == v.text; };
        if (!host::findAgain(cubase_.place) || !same(what.old) || !same(what.wanted)) return false;
        step_.foundAgain(cubase_.place.track, cubase_.place.generation);
        return true;
    }
    std::optional<edit::Reading> afterEdit(std::optional<edit::Reading> r) const
    {
        if (!cubase_.failed) return r;
        return edit::Reading{ edit::Result::Unknown, r ? r->reached : std::nullopt, failure() };
    }

    Cubase cubase_;
    edit::ParamStep step_;
    uint64_t visit_;
};

} // namespace

std::unique_ptr<edit::Step> parameterStep(const host::ParameterPlace& p, const Words& track, const Words& plugin, double seen, double wanted)
{
    edit::ParamRequest r;
    r.target.project = host::project();
    r.target.track = p.track;
    r.target.plugin = p.plugin;
    r.target.param = p.param;
    r.target.generation = p.generation;
    r.track = track;
    r.plugin = plugin;
    r.param = p.paramName;
    r.seen = seen;
    r.wanted = wanted;
    r.needsSelection = false;
    return std::make_unique<ParameterStep>(p, std::move(r));
}

} // namespace cunductor::requests
