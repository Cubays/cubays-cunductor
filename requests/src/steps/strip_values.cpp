#include "strip_values.h"

#include <algorithm>
#include <cmath>

#include "chain_step.h"
#include "cunductor/counted.h"
#include "cunductor/mixer.h"
#include "cunductor/plugin_state.h"
#include "cunductor/strip.h"
#include "cunductor/texts.h"
#include "curve_read.h"
#include "strip_names.h"
#include "under_curve.h"

namespace cunductor::requests {
namespace {

using Places = std::vector<host::ParameterPlace>;

bool same(double a, double b) { return std::fabs(a - b) < 1e-5; }     // finer than any control, and Cubase holds some in single precision

const host::ParameterPlace* placeOf(const Places& all, uint32_t param)
{
    const auto p = std::find_if(all.begin(), all.end(), [&](const host::ParameterPlace& x) { return x.param == param; });
    return p == all.end() ? nullptr : &*p;
}

void add(Words& all, const Words& one) { all = all.empty() ? one : say(texts::kPair, all, one); }
Words named(const std::vector<StripValue>& values, size_t i, const Words& text)
{
    const Words& label = values[i].label;
    return label.empty() || (i && values[i - 1].label == label) ? text : label + Words(" ") + text;
}

host::CurveTarget curveOn(const host::ParameterPlace& p) { return { host::CurveKind::Parameter, 0, p.plugin, 0, p.param }; }

class ValuesStep final : public ChainStep {
public:
    ValuesStep(ValuesChange c, edit::Description what) : ChainStep(std::move(what)), track_(std::move(c.track)), slot_(c.slot), module_(std::move(c.module)), loads_(c.loads), values_(std::move(c.values)), shown_(std::move(c.shown)) {}

    edit::Check check() override
    {
        if (!track_->handle) return notYet(*track_, say("whether the new track takes it"));
        if (const Words other = otherTrack(*track_); !other.empty()) return changed(other);
        const std::optional<host::Slot> now = host::readSlot(channelNow(*track_), slot_);
        if (!now) return refuses(say("the track has no such slot"));
        if (!now->device || (!module_.empty() && now->identity != module_)) return loads_ ? edit::Check{ edit::Check::Verdict::Later, edit::Refusal::None, say("whether the new module takes it") } : no(edit::Refusal::PluginReplaced);
        device_ = now->device;          // before the first write the same module will do, and is the one that is meant from then on
        const Places all = host::parametersOf(now->device);
        for (StripValue& v : values_) {
            if (!v.name.empty())
                if (const Words why = lookUp(v, all); !why.empty()) return refuses(why);
            const host::ParameterPlace* p = placeOf(all, v.param);
            const host::ParameterState s = p ? host::readParameter(*p) : host::ParameterState();
            const std::optional<double> value = v.bypass ? bypassed() : s.value;
            if (!s.there || !value) return no(edit::Refusal::Unreadable);
            if (v.seen && !same(*value, *v.seen)) return no(edit::Refusal::ValueChanged);
            if (s.automationWrite.value_or(true)) return no(edit::Refusal::WriteAutomation);
            if (s.modulated.value_or(true)) return no(edit::Refusal::Modulated);
            if (curveMoves(curveOn(*p))) return refuses(say("a curve moves this parameter now"));
            if (v.bypass)
                if (const edit::Check c = checkOf(host::bypassSlot(channelNow(*track_), slot_, now->device, v.wanted > 0.5, true)); c.verdict != edit::Check::Verdict::Go) return c;
        }
        return goes();
    }

    std::optional<bool> there() override
    {
        const std::vector<Now> now = look();
        if (now.empty()) return false;
        bool ours = false, away = false, moved = false;
        const bool asItCame = loads_ && std::equal(was_.begin(), was_.end(), left_.begin(), left_.end(), same);     // what was asked for is what a new one has
        for (size_t i = 0; i < now.size(); ++i) {
            const bool isBack = !asItCame && same(now[i].value, was_[i]);
            ours |= !isBack && same(now[i].value, left_[i]);
            away |= !isBack;
            moved |= now[i].curve != Curve::No;
        }
        return ours ? std::optional(true) : away || moved ? std::nullopt : std::optional(false);
    }

    bool lost() override { return !module_.empty() && !host::pluginThere(device_); }
    edit::Check checkPutBack(bool over) override
    {
        const std::vector<Now> now = look();
        if (now.empty()) return module_.empty() ? nothingThere() : no(edit::Refusal::PluginReplaced);
        const Places all = places();
        back_.assign(now.size(), std::nullopt);
        size_t away = 0, his = 0;
        Words stays, shown;
        for (size_t i = 0; i < now.size(); ++i) {
            if (now[i].curve == Curve::Moves) return refuses(underCurve());
            if (same(now[i].value, was_[i])) continue;
            ++away;
            const bool ours = same(now[i].value, left_[i]) || now[i].curve == Curve::Rests;
            if (ours || over) back_[i] = was_[i];
            if (ours) continue;
            ++his;
            const host::ParameterPlace* p = placeOf(all, values_[i].param);
            const Words text = shownAs(*p, now[i].value), name = values_[i].label.empty() ? Words(p->paramName) : values_[i].label;
            add(shown, name + Words(" ") + text);
            stays = stays.empty() ? name : say(texts::kComma, stays, name);
        }
        if (!away) return nothingThere();
        const auto found = [&](edit::Check c) { return his ? withHis(std::move(c), { shown, {} }) : c; };
        if (!over && his == away) return found(no(edit::Refusal::ValueChanged));
        for (const host::ParameterPlace& p : all)
            if (const auto v = std::find_if(values_.begin(), values_.end(), [&](const StripValue& x) { return x.param == p.param; }); v != values_.end() && host::readParameter(p).automationWrite.value_or(true)) return no(edit::Refusal::WriteAutomation);
        partly_ = his && !over;
        return found(goes(partly_ ? leftAlone(stays, his) : Words()));
    }

protected:
    edit::Progress go(bool back, int) override
    {
        using S = edit::Progress::Status;
        const std::vector<Now> now = look();
        const Places all = places();
        if (now.empty()) return { S::Nothing, say("the plug-in is not there any more") };
        if (!back) {
            was_.clear();
            for (const Now& n : now) was_.push_back(n.value);
            left_ = was_;
        }
        const auto aim = [&](size_t i) { return back ? back_[i] : std::optional(values_[i].wanted); };
        failed_ = false;
        // First what can be refused: then nothing has been written yet.
        for (size_t i = 0; i < values_.size(); ++i)
            if (values_[i].bypass && aim(i) && !same(now[i].value, *aim(i)))
                if (const edit::Progress p = progressOf(host::bypassSlot(channelNow(*track_), slot_, all.front().plugin, *aim(i) > 0.5)); p.status != S::Done) return p;
        host::resetMergeWindow();
        for (size_t i = 0; i < values_.size() && !failed_; ++i) {
            const host::ParameterPlace* p = placeOf(all, values_[i].param);
            if (values_[i].bypass || !aim(i) || same(now[i].value, *aim(i))) continue;
            failed_ = !host::beginEdit(*p) || !host::performEdit(*p, *aim(i));
            failed_ |= !host::endEdit(*p);
        }
        return { S::Done, {} };
    }

    std::optional<edit::Reading> read(bool back) override
    {
        const std::vector<Now> now = look();
        if (now.empty()) return edit::Reading{ edit::Result::NotConfirmed, std::nullopt, {} };
        const Places all = places();
        edit::Reading r{ back && partly_ ? edit::Result::Partly : edit::Result::Applied, edit::Value{}, {} };
        bool off = false, moved = false;
        for (size_t i = 0; i < now.size(); ++i) {
            if (!shown_) add(r.reached->text, named(values_, i, shownAs(*placeOf(all, values_[i].param), now[i].value)));
            const std::optional<double> aim = back ? back_[i] : std::optional(values_[i].wanted);
            if (!aim || same(now[i].value, *aim)) continue;
            off = true;
            moved |= !back && !same(now[i].value, was_[i]);
        }
        if (shown_) r.reached->text = shown_(channelNow(*track_));
        if (!back)
            for (size_t i = 0; i < now.size(); ++i) left_[i] = now[i].value;
        if (failed_) return edit::Reading{ edit::Result::Unknown, r.reached, say("the plug-in failed while it was being changed") };
        if (!off) return r;
        r.result = back ? edit::Result::NotConfirmed : moved ? edit::Result::DifferentValue : edit::Result::TakenBack;
        if (r.result == edit::Result::TakenBack) r.detail = say("Cubase has set it back, most likely automation");
        return r;
    }

private:
    struct Now {
        double value;
        Curve curve;
    };

    static edit::Check no(edit::Refusal why) { return { edit::Check::Verdict::Refuse, why, {} }; }
    bool isIt(const host::Slot& s) const { return s.device && (module_.empty() || s.device == device_); }
    std::optional<double> bypassed() const
    {
        const std::optional<bool> on = host::slotBypassed(channelNow(*track_), slot_);
        return on ? std::optional(*on ? 1.0 : 0.0) : std::nullopt;
    }
    Places places() const
    {
        const uint64_t channel = channelNow(*track_);
        const std::optional<host::Slot> now = channel ? host::readSlot(channel, slot_) : std::nullopt;
        return now && isIt(*now) ? host::parametersOf(now->device) : Places();
    }
    // All of them, or none when one cannot be read.
    std::vector<Now> look() const
    {
        const Places all = places();
        std::vector<Now> out;
        for (const StripValue& v : values_) {
            const host::ParameterPlace* p = placeOf(all, v.param);
            const std::optional<double> value = !p ? std::nullopt : v.bypass ? bypassed() : host::readParameter(*p).value;
            if (!value) return {};
            out.push_back({ *value, curveAt(curveOn(*p)) });
        }
        return out;
    }
    // Of a module that was not there when the step was made.
    static Words lookUp(StripValue& v, const Places& all)
    {
        const auto p = std::find_if(all.begin(), all.end(), [&](const host::ParameterPlace& x) { return alikeNames(x.paramName, v.name); });
        const std::optional<double> value = p == all.end() ? std::nullopt : valueMeant(*p, v.name, v.text).value;
        if (!value) return say("the module does not take \"{0}\" for \"{1}\"", v.text, v.name);
        v.param = p->param;
        v.wanted = *value;
        v.name.clear();
        return {};
    }

    const ThingRef track_;
    const int slot_;
    const std::string module_;
    const bool loads_;
    uint64_t device_ = 0;                           // the module
    std::vector<StripValue> values_;
    const std::function<Words(uint64_t)> shown_;
    std::vector<double> was_, left_;                // what the write found, and what it left
    std::vector<std::optional<double>> back_;       // where each goes with a put back; none = it stays
    bool partly_ = false, failed_ = false;
};

} // namespace

std::unique_ptr<edit::Step> valuesStep(ValuesChange change, edit::Description what) { return std::make_unique<ValuesStep>(std::move(change), std::move(what)); }

// A switch says the same in every language of Cubase.
static Words inHisWords(const std::string& text) { return text == "On" ? say("On") : text == "Off" ? say("Off") : Words(text); }

Words shownAs(const host::ParameterPlace& place, double value)
{
    return inHisWords(host::parameterText(place, value));
}

Words listed(const std::vector<StripValue>& values, const Places& of, bool old)
{
    Words all;
    for (size_t i = 0; i < values.size(); ++i) {
        const StripValue& v = values[i];
        const host::ParameterPlace* p = placeOf(of, v.param);
        if (old && !v.seen) continue;
        add(all, named(values, i, p ? shownAs(*p, old ? *v.seen : v.wanted) : inHisWords(v.text)));
    }
    return all;
}

uint64_t someDevice(int slot, TaskDraft& draft)
{
    const auto in = [&](uint64_t channel) {
        const std::optional<host::Slot> s = channel ? host::readSlot(channel, slot) : std::nullopt;
        return s ? s->device : 0;
    };
    if (const uint64_t device = in(host::someOutput())) return device;
    for (const host::TrackNames::Row& row : draft.tracks().rows)
        if (const uint64_t device = in(host::channelOf(row.track))) return device;
    return 0;
}

uint32_t SectionMeant::param(const char* name) const { return host::parameterCalled(values.front().plugin, name).value_or(UINT32_MAX); }
const host::ParameterPlace& SectionMeant::at(uint32_t param) const
{
    static const host::ParameterPlace kNone;
    const host::ParameterPlace* p = placeOf(values, param);
    return p ? *p : kNone;
}

SectionMeant sectionMeant(const Json& args, int slot, TaskDraft& draft)
{
    SectionMeant m;
    const auto none = [&](const char* reason, std::string why) {
        m.track = nullptr;
        m.reason = reason;
        m.why = std::move(why);
        return m;
    };
    if (const std::string why = host::stripMissing(); !why.empty()) return none("unavailable", "This cannot be done here: " + why + '.');
    const Meant track = trackMeant(args["track"].str(), draft);
    if (!track.thing) return none(track.reason, track.why);
    m.track = track.thing;
    if (m.track->made) {
        if (!kindOf(m.track->type)->signal) return none("no_strip", lacks(*track.thing, "EQ and no channel strip"));
    } else {
        const std::optional<host::Slot> now = host::readSlot(channelNow(*m.track), slot);
        if (!now || !now->device) return none("no_strip", lacks(*track.thing, "EQ and no channel strip"));
        m.device = now->device;
    }
    m.values = host::parametersOf(m.device ? m.device : someDevice(slot, draft));
    if (m.values.empty()) return none("unreadable", "Cubase does not say what can be set there.");
    return m;
}

std::optional<MadeStep> addValue(const SectionMeant& in, const char* cubase, const std::string& name, const std::string& text, Words label, std::vector<StripValue>& values)
{
    const uint32_t param = in.param(cubase);
    const ValueMeant v = valueMeant(in.at(param), name, text);
    if (!v.value) {
        MadeStep no = noStep("bad_value", v.why);
        no.choices = v.choices;
        return no;
    }
    values.push_back({ .param = param, .label = std::move(label), .wanted = *v.value });
    return std::nullopt;
}

void addSwitch(const SectionMeant& in, const char* cubase, bool on, Words label, std::vector<StripValue>& values)
{
    values.push_back({ .param = in.param(cubase), .bypass = std::string_view(cubase) == "bypass", .label = std::move(label), .wanted = on ? 1.0 : 0.0 });
}

ValueMeant valueMeant(const host::ParameterPlace& place, const std::string& name, const std::string& text)
{
    host::TextValue v = host::valueForText(place, text);
    // "40 %" for one that shows a bare number.
    if (const size_t end = text.find_last_of("0123456789"); !v.value && place.steps == 0 && end != std::string::npos && end + 1 < text.size() && std::isdigit((unsigned char)host::parameterText(place, 1).back()))
        if (const host::TextValue bare = host::valueForText(place, text.substr(0, end + 1)); bare.value) v = bare;
    if (v.value) return { v.value, {}, {} };
    ValueMeant none{ std::nullopt, {}, Json::array() };
    if (place.steps > 0) {
        none.why = '"' + name + "\" cannot be \"" + text + "\" here. \"choices\" has what it can be.";
        for (int i = 0; i <= place.steps; ++i) none.choices.push(shownAs(place, (double)i / place.steps).en());
    } else {
        none.why = '"' + name + "\" goes from \"" + shownAs(place, 0).en() + "\" to \"" + shownAs(place, 1).en() + "\", not \"" + text + "\".";
        for (const auto& [value, shown] : v.choices) none.choices.push(shown);
    }
    return none;
}

std::optional<MadeStep> settle(const ThingRef& track, int slot, uint64_t device, const Places& of, std::vector<StripValue>& values, TaskDraft& draft)
{
    std::vector<StripValue> left;
    for (StripValue& v : values) {
        const host::ParameterPlace* p = placeOf(of, v.param);
        const std::string claim = device ? "parameter " + std::to_string(device) + ' ' + std::to_string(v.param) : "value " + std::to_string(v.param) + ' ' + keyOf(track) + ' ' + (p ? p->pluginName : v.name);
        if (!draft.claim(claim)) return noStep("twice", "An earlier step of this task sets " + (p ? '"' + p->paramName + '"' : "the same value") + " there already.");
        if (!device || !p) {
            left.push_back(std::move(v));
            continue;
        }
        const std::string key = valueKey(device, v.param);
        if (curveMoves(curveOn(*p))) return noStep("automation_holds", heldBy(draft, key, "A curve moves \"" + p->paramName + "\"."));
        const std::optional<bool> bypassed = v.bypass ? host::slotBypassed(channelNow(*track), slot) : std::nullopt;
        v.seen = v.bypass ? (bypassed ? std::optional(*bypassed ? 1.0 : 0.0) : std::nullopt) : host::readParameter(*p).value;
        if (!v.seen) return noStep("unreadable", "Cubase does not say what \"" + p->paramName + "\" is now.");
        if (same(*v.seen, v.wanted)) {
            if (auto no = curveBefore(draft, key)) return no;
            draft.wants(key);
            continue;
        }
        draft.sets(key);
        left.push_back(std::move(v));
    }
    values = std::move(left);
    return std::nullopt;
}

} // namespace cunductor::requests
