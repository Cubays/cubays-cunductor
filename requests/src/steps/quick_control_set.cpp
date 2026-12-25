// {"kind":"quick_control.point","track":"t-..","number":3,"plugin":"p-..","parameter":12}, or "value":"volume" instead of a parameter;
// without "track": a Quick Control of the plug-in itself. {"kind":"quick_control.clear","track":"t-..","number":3}
// {"kind":"quick_control.set","track":"t-..","number":3,"to":"-6 dB"}: the value it points to.
// Cubase keeps no undo of what one points to: put back points it to what was there.
#include "chain_step.h"
#include "cunductor/messages.h"
#include "cunductor/plugin_state.h"
#include "cunductor/quick_control.h"
#include "cunductor/texts.h"
#include "modulated_value.h"
#include "names.h"

namespace cunductor::requests {
namespace {

using host::ModulatedValue;
using host::QuickControl;
using Points = std::optional<ModulatedValue>;           // none = to nothing

// Of a track, or with `plug` of that plug-in.
struct Control {
    ThingRef track;
    PlugRef plug;
    int number = 0;                 // from 0
    std::vector<Words> target;
    QuickControl now;

    uint64_t device() const { return plug ? deviceNow(*plug) : channelNow(*track); }
    std::optional<QuickControl> read() const
    {
        const std::vector<QuickControl> all = host::quickControlsOf(device());
        return (size_t)number < all.size() ? std::optional(all[(size_t)number]) : std::nullopt;
    }
};

class PointStep final : public ChainStep {
public:
    PointStep(Control c, std::optional<ModulationTarget> to, edit::Description what) : ChainStep(std::move(what)), c_(std::move(c)), to_(std::move(to)), was_(c_.now.to) {}

    edit::Check check() override
    {
        if (const Words other = c_.track ? otherTrack(*c_.track) : Words(); !other.empty()) return changed(other);
        if (c_.plug) deviceMeant(*c_.plug);
        if (to_ && to_->plug) deviceMeant(*to_->plug);
        const std::optional<QuickControl> is = c_.read();
        if (!is || (to_ && !to_->now())) return gone();
        if (is->to != c_.now.to) return { edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} };
        return checkOf(point(wanted(), true));
    }

    std::optional<bool> there() override
    {
        const std::optional<QuickControl> is = c_.read();
        return !is ? std::optional(false) : is->to == wanted() ? std::optional(true) : is->to == was_ ? std::optional(false) : std::nullopt;
    }
    bool lost() override { return !c_.read(); }
    edit::Check checkPutBack(bool over) override
    {
        const std::optional<QuickControl> is = c_.read();
        if (!is) return gone();
        if (is->to == was_) return nothingThere();
        const edit::Check c = checkOf(point(was_, true));
        if (is->to == wanted()) return c;
        return withHis(over ? c : edit::Check{ edit::Check::Verdict::Refuse, edit::Refusal::ValueChanged, {} }, { textOf(*is), {} });
    }

    static Words textOf(const QuickControl& q) { return q.to ? Words(q.name) : say("None"); }

protected:
    edit::Progress go(bool back, int) override { return progressOf(point(back ? was_ : wanted(), false)); }
    std::optional<edit::Reading> read(bool back) override
    {
        const std::optional<QuickControl> is = c_.read();
        if (!is) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, {} };
        return edit::Reading{ is->to == (back ? was_ : wanted()) ? edit::Result::Applied : edit::Result::NotConfirmed, edit::Value{ textOf(*is), {} }, {} };
    }

private:
    static edit::Check gone() { return { edit::Check::Verdict::Refuse, edit::Refusal::PluginReplaced, {} }; }
    Points wanted() const { return to_ ? to_->now() : std::nullopt; }
    host::ChainWritten point(const Points& to, bool tryOnly) const { return host::pointQuickControl(c_.device(), c_.number, to, tryOnly); }

    const Control c_;
    const std::optional<ModulationTarget> to_;
    const Points was_;
};

// none = `out` is it, else why not. Its key is claimed.
std::optional<MadeStep> controlMeant(const Json& args, TaskDraft& draft, Control& out)
{
    const std::string &track = args["track"].str(), &plugin = args["plugin"].str();
    if ((track.empty() && plugin.empty()) || !args["number"].isInt()) return noStep("bad_step", "It needs \"track\", or \"plugin\" for one of the plug-in itself, and \"number\", from 1.");
    if (const std::string why = host::quickControlsMissing(); !why.empty()) return noStep("unavailable", "This cannot be done here: " + why + '.');
    std::string whose;
    if (!track.empty()) {
        const Meant m = trackMeant(track, draft);
        if (!m.thing) return noStep(m.reason, m.why);
        if (m.thing->made) return noStep("no_controls_yet", "The Quick Controls of a track that this task makes are there once it is done. Do this in a second task.");
        out.track = m.thing;
        out.target = { m.thing->label };
        whose = keyOf(m.thing);
        draft.touches(m.thing);
    } else {
        if (plugin.starts_with('$')) return noStep("no_plugin_yet", '"' + plugin + "\" is made by this task, so its plug-ins have no id yet. Do this in a second task.");
        PlugMeant m = plugMeant(plugin, draft);
        if (!m.plug) return noStep(m.reason, m.why);
        if (takenOut(m.plug->device, draft)) return noStep("twice", "An earlier step of this task takes this plug-in out.");
        out.plug = m.plug;
        out.track = m.plug->track;
        if (m.plug->track) out.target = { m.plug->track->label };
        out.target.push_back(m.label);
        whose = std::to_string(m.plug->device);
        draft.touchesPlugin(m.plug->device);
    }
    const int64_t number = args["number"].intOr(0);
    const size_t count = host::quickControlsOf(out.device()).size();
    if (!count) return noStep("no_quick_controls", out.plug ? "This plug-in has no Quick Controls." : lacks(*out.track, "Quick Controls"));
    if (number < 1 || (size_t)number > count) return noStep("bad_value", "\"number\" goes from 1 to " + std::to_string(count) + '.');
    out.number = (int)number - 1;
    out.target.push_back(say("Quick Control {0}", (int)number));
    if (!draft.claim("quick control " + whose + ' ' + std::to_string(number))) return noStep("twice", "An earlier step of this task is about this Quick Control already.");
    out.now = *out.read();
    return std::nullopt;
}

MadeStep pointStep(Control c, std::optional<ModulationTarget> to)
{
    if (c.now.to && !c.now.to->device) return noStep("unreadable", "It points to something Cubase does not name, so it could not be put back. The user has to change it.");
    edit::Description d;
    d.action = !to ? edit::Action::Delete : c.now.to ? edit::Action::Change : edit::Action::Create;
    d.replaces = c.now.to.has_value();
    d.noun = say("Quick Control");
    d.target = c.target;
    if (c.now.to) d.old.text = PointStep::textOf(c.now);
    if (to) d.wanted.text = to->label;
    return { std::make_unique<PointStep>(std::move(c), std::move(to), std::move(d)) };
}

} // namespace

Json quickControlsRead(uint64_t device, bool ofTrack)
{
    Json all = Json::array();
    int number = 0;
    for (const QuickControl& q : host::quickControlsOf(device)) {
        ++number;
        if (!q.to) continue;
        Json one = Json::object().set("number", number).set("name", q.name).set("text", q.text);
        const Json to = valueRead(*q.to);
        for (const Json::Member& m : to.members())
            if (ofTrack || m.first == "parameter" || m.first == "value") one.set(m.first, m.second);
        all.push(std::move(one));
    }
    return all;
}

MadeStep quickControlPoint(const Json& args, TaskDraft& draft)
{
    Control c;
    if (auto no = controlMeant(args, draft, c)) return std::move(*no);
    if (c.plug && !c.track) return noStep("unavailable", "This instrument is on no track, so its Quick Controls are left alone: the user can set them.");
    ModulationTarget to = targetMeant(args, c.track, draft);
    if (!to.track) return noStep(to.reason, to.why);
    if (c.now.to == to.now()) return noStep("no_change", "It points to that already.");
    if (const host::ChainWritten tried = host::pointQuickControl(c.device(), c.number, to.now(), true); tried.how == host::ChainWritten::How::Refused) return noStep("cannot_point", "It cannot: " + tried.why.en() + '.');
    return pointStep(std::move(c), std::move(to));
}

MadeStep quickControlClear(const Json& args, TaskDraft& draft)
{
    Control c;
    if (auto no = controlMeant(args, draft, c)) return std::move(*no);
    if (!c.now.to) return noStep("no_change", "It points to nothing already.");
    return pointStep(std::move(c), std::nullopt);
}

// The value goes the way of the step that is for it, and is put back by that one.
MadeStep quickControlSet(const Json& args, TaskDraft& draft)
{
    Control c;
    if (auto no = controlMeant(args, draft, c)) return std::move(*no);
    if (!c.now.to) return noStep("points_to_nothing", "This Quick Control points to nothing. quick_control.point lets it point to a value.");
    using Kind = ModulatedValue::Kind;
    const Json& to = args["to"];
    if (c.now.to->kind == Kind::Parameter)
        return parameterSet(Json::object().set("plugin", host::pluginId(c.now.to->device)).set("parameter", (int64_t)c.now.to->number).set("to", to).set("to_value", args["to_value"]), draft);
    const std::string what = '"' + c.now.name + '"';
    if (c.now.to->kind == Kind::Other) return noStep("cannot_be_set", "It points to " + what + ", which no step of Cunductor sets through it. Is there one for that value itself, take that; else the user can turn it.");
    if (!to.isString()) return noStep("bad_step", "It points to " + what + ", a value of the mixer: say it with \"to\", as Cubase shows it.");
    Json value = Json::object().set("track", args["track"]);
    if (c.now.to->kind == Kind::SendLevel) return sendSet(value.set("send", (int64_t)c.now.to->number + 1).set("level", to), draft);
    return mixSet(value.set(c.now.to->kind == Kind::Volume ? "volume" : "pan", to), draft);
}

} // namespace cunductor::requests
