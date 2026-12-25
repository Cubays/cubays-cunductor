// "channel": what one mixer channel is set to beside its fader: the Pre section, the EQ, the channel strip, its modulators, and what keys
// its plug-ins.
//   args {"track":"t-.."}
#include <algorithm>
#include <cmath>

#include "cunductor/host.h"
#include "cunductor/mixer.h"
#include "cunductor/modulation.h"
#include "cunductor/routing.h"
#include "cunductor/side_chain.h"
#include "cunductor/song_track.h"
#include "cunductor/strip.h"
#include "curve_read.h"
#include "list.h"
#include "messages_of.h"
#include "steps/modulated_value.h"
#include "steps/modulator_kinds.h"
#include "steps/sampler_values.h"
#include "steps/strip_names.h"
#include "steps/strip_values.h"

namespace cunductor::requests {
namespace {

// What the slot of a channel holds, with every value of it as Cubase shows it.
class Held {
public:
    Held(uint64_t channel, int slot) : slot_(host::readSlot(channel, slot)), bypassed_(host::slotBypassed(channel, slot).value_or(false))
    {
        if (there()) places_ = host::parametersOf(slot_->device);
    }
    bool there() const { return slot_ && slot_->device; }
    uint64_t device() const { return slot_->device; }
    const std::string& name() const { return slot_->name; }
    const std::vector<host::ParameterPlace>& places() const { return places_; }

    std::string text(const host::ParameterPlace& p) const
    {
        const std::optional<double> v = host::readParameter(p).value;
        const std::string text = v ? shownAs(p, *v).en() : "cannot be read";
        return curveMoves({ host::CurveKind::Parameter, 0, p.plugin, 0, p.param }) ? movedText(text) : text;
    }
    std::string text(const std::string& cubase) const
    {
        const host::ParameterPlace* p = place(cubase);
        return p ? text(*p) : "cannot be read";
    }
    // A switch is true or false, unless a curve moves it.
    Json isOn(const std::string& cubase) const
    {
        const std::string now = text(cubase);
        return now == "On" ? Json(true) : now == "Off" ? Json(false) : Json(now);
    }
    Json head() const
    {
        Json j = Json::object().set("plugin", host::pluginId(slot_->device));
        if (bypassed_) j.set("bypassed", true);
        return j;
    }

private:
    const host::ParameterPlace* place(const std::string& cubase) const
    {
        const std::optional<uint32_t> param = there() ? host::parameterCalled(slot_->device, cubase.c_str()) : std::nullopt;
        const auto p = std::find_if(places_.begin(), places_.end(), [&](const host::ParameterPlace& x) { return param && x.param == *param; });
        return p == places_.end() ? nullptr : &*p;
    }

    std::optional<host::Slot> slot_;
    bool bypassed_;
    std::vector<host::ParameterPlace> places_;
};

Json preOf(const Held& pre)
{
    const auto cut = [&](const std::string& key) {
        return Json::object().set("on", pre.isOn(key + "On")).set("freq", pre.text(key + "Freq")).set("slope", pre.text(key + "Slope"));
    };
    return pre.head().set("gain", pre.text("inputGain")).set("phase", pre.isOn("inputPhase")).set("low_cut", cut("lowCut")).set("high_cut", cut("highCut"));
}

Json eqOf(const Held& eq)
{
    Json bands = Json::array();
    for (int b = 1; b <= 4; ++b) {
        const std::string band = "band" + std::to_string(b) + ':';
        bands.push(Json::object().set("band", b).set("on", eq.isOn(band + "on")).set("type", eq.text(band + "type")).set("freq", eq.text(band + "freq")).set("gain", eq.text(band + "gain")).set("q", eq.text(band + "q")));
    }
    return eq.head().set("bands", std::move(bands));
}

Json stripOf(uint64_t channel)
{
    Json places = Json::array();
    for (const int slot : host::stripPlaces(channel)) {
        const StripPlace* place = placeAt(slot);
        if (!place) continue;
        Json j = Json::object().set("place", place->word);
        if (slot != host::kEqSlot) {
            if (const Held module(channel, slot); module.there()) {
                j.set("module", module.name());
                const Json head = module.head();
                for (const Json::Member& m : head.members()) j.set(m.first, m.second);
                Json values = Json::array();
                for (const host::ParameterPlace& p : module.places())
                    if (!p.readOnly && !p.hidden && !p.bypass && p.paramName != "Gain Red Reset" && p.paramName != "VU-Out") values.push(Json::array().push(p.paramName).push(module.text(p)));
                j.set("values", std::move(values));
            }
            Json choices = Json::array();
            for (const host::InstalledPlugin& p : host::stripModules(slot)) choices.push(p.name);
            j.set("can_be", std::move(choices));
        }
        places.push(std::move(j));
    }
    return places;
}

// What of a modulator only shows something in its window, or has no name, is left out.
bool shows(const std::string& modulator, const host::ParameterPlace& p)
{
    const StripModule* known = modulatorCalled(modulator);
    return !p.readOnly && !p.hidden && !p.bypass && !p.paramName.empty() &&
           (!known || std::any_of(known->values.begin(), known->values.end(), [&](const ModuleValue& v) { return alikeNames(v.name, p.paramName); }));
}

Json modulatorsOf(uint64_t channel)
{
    Json all = Json::array();
    for (int i = 0, n = host::modulatorSlots(channel); i < n; ++i) {
        const Held modulator(channel, host::kModulatorSlot + i);
        if (!modulator.there()) continue;
        Json j = modulator.head().set("name", modulator.name()).set("slot", i + 1);
        Json values = Json::array();
        for (const host::ParameterPlace& p : modulator.places())
            if (shows(modulator.name(), p)) values.push(Json::array().push(p.paramName).push(modulator.text(p)));
        j.set("values", std::move(values)).set("moves", modulationsRead(modulator.device()));
        if (const char* window = onlyInWindow(modulator.name())) j.set("in_window", window);
        all.push(std::move(j));
    }
    return all;
}

// Every plug-in of the channel that has a side-chain.
Json sideChainsOf(uint64_t channel)
{
    Json all = Json::array();
    for (const int slot : host::pluginSlots(channel)) {
        const std::optional<host::Slot> s = host::readSlot(channel, slot);
        const std::optional<host::SideChain> side = s && s->device ? host::readSideChain(channel, slot) : std::nullopt;
        if (!side) continue;
        Json j = Json::object().set("plugin", host::pluginId(s->device)).set("name", s->name);
        if (host::isModulatorSlot(slot)) j.set("modulator", slot - host::kModulatorSlot + 1);
        else if (slot >= 0) j.set("slot", slot + 1);
        Json from = Json::array();
        for (const host::SideChainSource& in : host::sideChainSources(channel, slot)) {
            Json one = Json::object().set("name", host::channelName(in.channel));
            if (const uint64_t track = host::trackOf(in.channel)) one.set("track", host::trackId(track));
            if (in.send >= 0) {
                one.set("send", in.send + 1);
                if (const std::optional<host::Send> send = host::readSend(in.channel, in.send)) one.set("level", send->text);
            } else {
                one.set("by", in.send == -1 ? "output" : "direct routing");
            }
            if (!in.on) one.set("on", false);
            from.push(std::move(one));
        }
        all.push(std::move(j.set("on", side->on).set("from", std::move(from))));
    }
    return all;
}

} // namespace

Work channel(const Request& r)
{
    uint64_t handle = 0;
    if (const host::Found f = host::findTrack(r.args["track"].str(), handle); f != host::Found::Yes)
        return inOneTurn(Reply::refused(f == host::Found::OldId ? code::oldId : f == host::Found::UnknownId ? code::unknownId : code::gone));
    const std::optional<host::Track> t = host::readTrack(handle);
    const uint64_t channel = host::channelOf(handle);
    const std::string why = host::stripMissing();
    if (!why.empty()) return inOneTurn(Reply::good(Json::object().set("cannot_read", "unavailable").set("why", "The channel strip cannot be read here: " + why + '.')));
    const Held pre(channel, host::kPreSlot), eq(channel, host::kEqSlot);
    if (!channel || !eq.there()) return inOneTurn(Reply::good(Json::object().set("cannot_read", "no_strip").set("why", "This track has no EQ and no channel strip: MIDI and VCA tracks and folders have none.")));
    Json out = Json::object().set("track", t ? toJson(messageOf(*t)) : Json());
    if (pre.there()) out.set("pre", preOf(pre));
    if (t && t->type == std::string("sampler"))
        if (Json sampler = samplerWhole(handle); !sampler.isNull()) out.set("sampler", std::move(sampler));
    out.set("eq", eqOf(eq)).set("strip", stripOf(channel)).set("modulators", modulatorsOf(channel)).set("side_chains", sideChainsOf(channel)).set("quick_controls", quickControlsRead(channel, true));
    host::log("channel: read");
    return inOneTurn(Reply::good(std::move(out)));
}

} // namespace cunductor::requests
