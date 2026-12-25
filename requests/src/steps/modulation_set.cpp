// {"kind":"modulation.set","modulator":"p-..","plugin":"p-..","parameter":12,"depth":30}, or "value":"volume" instead of a parameter,
// also "polarity":"unipolar", "on":false. {"kind":"modulation.remove","modulator":"p-..","value":"volume"}
#include <algorithm>

#include "chain_step.h"
#include "cunductor/plugin_state.h"
#include "cunductor/texts.h"
#include "modulation_step.h"
#include "names.h"

namespace cunductor::requests {
namespace {

using host::Modulation;

std::optional<ModulationHow> howOf(const host::ModulatedValue& value, uint64_t modulator)
{
    for (const Modulation& m : host::modulationsOf(modulator))
        if (m.moves == value) return ModulationHow{ m.depth, m.bothWays, m.on };
    return std::nullopt;
}

class ModulationStep final : public ChainStep {
public:
    ModulationStep(ModulationChange c, edit::Description what) : ChainStep(std::move(what)), c_(std::move(c)) {}

    edit::Check check() override
    {
        Thing& track = *c_.modulator->track;
        if (!track.handle) return notYet(track, say("whether the new track takes it"));
        if (const Words other = otherTrack(track); !other.empty()) return changed(other);
        if (!deviceMeant(*c_.modulator)) return c_.modulator->made ? edit::Check{ edit::Check::Verdict::Later, edit::Refusal::None, say("whether the new modulator takes it") } : gone();
        if (c_.moves.plug) deviceMeant(*c_.moves.plug);
        if (!c_.moves.now()) return gone();
        if (now() != c_.old) return { edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} };
        return checkOf(change(c_.wanted, true));
    }

    std::optional<bool> there() override
    {
        const std::optional<ModulationHow> is = now();
        return lost() ? std::optional(false) : is == left_ ? std::optional(true) : is == was_ ? std::optional(false) : std::nullopt;
    }
    bool lost() override { return !deviceNow(*c_.modulator) || !c_.moves.now(); }
    edit::Check checkPutBack(bool over) override
    {
        if (lost()) return gone();
        const std::optional<ModulationHow> is = now();
        if (is == was_) return nothingThere();
        const edit::Check c = checkOf(change(was_, true));
        if (is == left_) return c;
        return withHis(over ? c : edit::Check{ edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} }, { textOf(is), {} });
    }

protected:
    edit::Progress go(bool back, int) override
    {
        if (lost()) return { edit::Progress::Status::Nothing, say("the plug-in is not there any more") };
        if (!back) was_ = now();
        return progressOf(change(back ? was_ : c_.wanted, false));
    }
    std::optional<edit::Reading> read(bool back) override
    {
        if (lost()) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, {} };
        const std::optional<ModulationHow> is = now();
        if (!back) left_ = is;
        const bool right = is == (back ? was_ : c_.wanted);
        return edit::Reading{ right ? edit::Result::Applied : back || is == was_ ? edit::Result::NotConfirmed : edit::Result::DifferentValue, edit::Value{ textOf(is), {} }, {} };
    }

private:
    static edit::Check gone() { return { edit::Check::Verdict::Refuse, edit::Refusal::PluginReplaced, {} }; }
    static Words textOf(const std::optional<ModulationHow>& how) { return how ? howText(*how) : say("None"); }
    std::optional<ModulationHow> now() const
    {
        const uint64_t modulator = deviceNow(*c_.modulator);
        const std::optional<host::ModulatedValue> value = c_.moves.now();
        return modulator && value ? howOf(*value, modulator) : std::nullopt;
    }
    host::ChainWritten change(const std::optional<ModulationHow>& to, bool tryOnly) const
    {
        const std::optional<ModulationHow> is = now();
        Modulation m{ deviceNow(*c_.modulator), 0, *c_.moves.now() };
        if (!to) return is ? host::cutModulation(m, tryOnly) : host::ChainWritten{ host::ChainWritten::How::Done, {} };
        m.depth = to->depth;
        m.bothWays = to->bothWays;
        m.on = to->on;
        return is ? host::setModulation(m, tryOnly) : host::connectModulation(m, tryOnly);
    }

    const ModulationChange c_;
    std::optional<ModulationHow> was_, left_;
};

// The modulator of modulation.set and modulation.remove, and what it moves.
struct ModulationMeant {
    PlugRef modulator;
    Words label;
    ModulationTarget moves;
    std::optional<ModulationHow> now;    // none = it does not move it
};
// none = `out` is it, else why not.
std::optional<MadeStep> modulationMeant(const Json& args, TaskDraft& draft, ModulationMeant& out)
{
    if (args["modulator"].str().empty()) return noStep("bad_step", "It needs \"modulator\".");
    if (const std::string why = host::modulatorsMissing(); !why.empty()) return noStep("unavailable", "This cannot be done here: " + why + '.');
    const InsertMeant m = modulatorMeant(args["modulator"].str(), draft, false);
    if (!m.plug) return noStep(m.reason, m.why);
    if (takenOut(m.plug->device, draft)) return noStep("twice", "An earlier step of this task takes this modulator out.");
    out = { m.plug, m.label, targetMeant(args, m.plug->track, draft), std::nullopt };
    if (!out.moves.track) return noStep(out.moves.reason, out.moves.why);
    if (!draft.claim("modulation " + std::to_string(m.plug->device) + ' ' + out.moves.key())) return noStep("twice", "An earlier step of this task sets this modulation already.");
    if (const auto value = out.moves.now()) out.now = howOf(*value, m.plug->device);
    draft.touches(m.plug->track);
    return std::nullopt;
}

} // namespace

MadeStep modulationStep(ModulationChange c)
{
    edit::Description d;
    d.action = !c.wanted ? edit::Action::Delete : c.old ? edit::Action::Change : edit::Action::Create;
    d.replaces = c.old.has_value();
    d.noun = say("modulation");
    d.target = { c.modulator->track->label, c.label, c.moves.label };
    if (c.old) d.old.text = howText(*c.old);
    if (c.wanted) d.wanted.text = howText(*c.wanted);
    if (c.modulator->made) d.needs = { c.modulator->step };
    const PlugRef modulator = c.modulator;
    return { std::make_unique<ModulationStep>(std::move(c), std::move(d)), [modulator] { if (atHand(*modulator->track)) host::showModulators(modulator->track->handle); } };
}

std::optional<MadeStep> modulationsOfNew(const Json& moves, const PlugRef& modulator, TaskDraft& draft, std::vector<MadeStep>& rest)
{
    const Words label = say("{0} (modulator {1})", modulator->name, modulator->slot - host::kModulatorSlot + 1);
    std::vector<std::string> keys;
    for (const Json& one : moves.items()) {
        ModulationTarget value = targetMeant(one, modulator->track, draft);
        if (!value.track) return noStep(value.reason, value.why);
        ModulationHow how;
        if (const std::string why = howMeant(one, std::nullopt, how); !why.empty()) return noStep("bad_step", why);
        if (std::find(keys.begin(), keys.end(), value.key()) != keys.end()) return noStep("twice", "\"moves\" has the same value twice.");
        keys.push_back(value.key());
        rest.push_back(modulationStep({ modulator, label, std::move(value), std::nullopt, how }));
    }
    return std::nullopt;
}

MadeStep modulationSet(const Json& args, TaskDraft& draft)
{
    ModulationMeant m;
    if (auto no = modulationMeant(args, draft, m)) return std::move(*no);
    ModulationHow how;
    if (const std::string why = howMeant(args, m.now, how); !why.empty()) return noStep("bad_step", why);
    if (m.now == how) return noStep("no_change", '"' + m.modulator->name + "\" moves it like that already.");
    if (const auto value = m.moves.now(); !m.now && value)
        if (const host::ChainWritten tried = host::connectModulation({ m.modulator->device, 0, *value, how.depth, how.bothWays, how.on }, true); tried.how == host::ChainWritten::How::Refused)
            return noStep("cannot_be_modulated", "It cannot be: " + tried.why.en() + '.');
    return modulationStep({ m.modulator, m.label, std::move(m.moves), m.now, how });
}

MadeStep modulationRemove(const Json& args, TaskDraft& draft)
{
    ModulationMeant m;
    if (auto no = modulationMeant(args, draft, m)) return std::move(*no);
    if (!m.now) return noStep("no_change", '"' + m.modulator->name + "\" does not move this value. \"modulators\" in cunductor_channel has what it moves.");
    return modulationStep({ m.modulator, m.label, std::move(m.moves), m.now, std::nullopt });
}

} // namespace cunductor::requests
