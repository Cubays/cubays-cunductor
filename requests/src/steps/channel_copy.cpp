// {"kind":"channel.copy","from":"t-..","to":["t-..","$gtr"],"what":["inserts","eq"]}      without "what": inserts, eq, strip, pre, sends
// One element of the task and many changes: each slot, section and send that differs is a step like any other, made by what makes those.
// What the target has in a place goes, also where the source has nothing: as Cubase pastes the settings of a channel.
#include <algorithm>
#include <iterator>
#include <set>
#include <sstream>

#include "chain_step.h"
#include "cunductor/counted.h"
#include "cunductor/mixer.h"
#include "cunductor/plugin_state.h"
#include "cunductor/routing.h"
#include "cunductor/side_chain.h"
#include "cunductor/song_track.h"
#include "cunductor/strip.h"
#include "cunductor/texts.h"
#include "list.h"
#include "slot_step.h"
#include "strip_values.h"

namespace cunductor::requests {
namespace {

const char* const kParts[] = { "inserts", "strip", "eq", "pre", "sends", "output", "volume", "pan" };        // in the order they are written
const std::set<std::string> kUsual = { "inserts", "strip", "eq", "pre", "sends" };                            // the others are the track's own place in the mix

struct Copying {
    const ThingRef from;
    const uint64_t source;                      // its channel
    ThingRef to;
    uint64_t target = 0;                        // 0 = the track is still to be made
    std::string ref;                            // ... as the client named it
    TaskDraft& draft;
    const size_t first;                         // the step the first change will be
    std::vector<MadeStep> made;
    std::vector<std::string> sideChained, missing;
    std::optional<MadeStep> no;                 // why it cannot be done

    // False = it ends here.
    bool take(MadeStep step)
    {
        if (!step.step && step.reason == "no_change") return true;
        if (!step.step) {
            step.why = "On \"" + to->name + "\": " + step.why;
            no = std::move(step);
            return false;
        }
        draft.touches(to);
        made.push_back(std::move(step));
        draft.step = first + made.size();
        return true;
    }
    bool stop(const char* reason, std::string why) { return take(noStep(reason, std::move(why))); }
};

bool isAlike(const host::Slot& a, const host::Slot& b, const host::KeptState& settings)
{
    return a.identity == b.identity && a.on == b.on && a.bypassed == b.bypassed && alike(settings, host::readState(b.device)) == Alike::Yes;
}

bool copySlot(Copying& c, int slot)
{
    const std::optional<host::Slot> source = host::readSlot(c.source, slot), there = c.target ? host::readSlot(c.target, slot) : std::nullopt;
    const host::Slot from = source.value_or(host::Slot{}), old = there.value_or(host::Slot{});
    if (!from.device && !old.device) return true;
    if (from.missing) {
        c.missing.push_back(from.name);
        return true;
    }
    if (c.target && !there) return c.stop("no_slot", "The channel has no " + slotName(slot).en() + '.');
    const host::KeptState settings = from.device ? host::readState(from.device) : nullptr;
    if (from.device && !settings) return c.stop("unreadable", '"' + from.name + "\" on \"" + c.from->name + "\" does not give its settings, so it cannot be copied.");
    if (from.device && host::readSideChain(c.source, slot).value_or(host::SideChain{}).on) c.sideChained.push_back(from.name);
    if (from.device && old.device && isAlike(from, old, settings)) return true;
    if (!c.draft.claim("slot " + std::to_string(slot) + ' ' + keyOf(c.to))) return c.stop("twice", "An earlier step of this task changes " + slotName(slot).en() + " already.");
    if (old.device) markTakenOut(old.device, c.draft);
    const auto plug = std::make_shared<Plug>(Plug{ c.to, slot, 0, from.identity, from.name, c.draft.step, true });
    if (from.device && slot < host::kGateSlot) c.to->effect |= c.to->made;
    MadeStep step{ slotStep({ .plug = plug, .old = old, .start = { from.on, from.bypassed, settings, c.from->label } }) };
    if (from.device) step.id = [plug] { return host::pluginId(deviceNow(*plug)); };
    if (from.device && slot < host::kGateSlot) step.open = [plug] { showWindow(*plug); };
    return c.take(std::move(step));
}

bool copyInserts(Copying& c)
{
    if (auto no = afterMove(c.to, c.draft)) return c.take(std::move(*no));
    for (int i = 0, n = std::max(host::insertSlots(c.source), host::insertSlots(c.target)); i < n; ++i)
        if (!copySlot(c, i)) return false;
    return true;
}
bool copyStrip(Copying& c)
{
    for (const int slot : host::stripPlaces(c.source))
        if (slot != host::kEqSlot && !copySlot(c, slot)) return false;
    return true;
}

// The EQ or the Pre section of a channel, as far as it is heard.
struct Section {
    uint64_t device = 0;
    bool bypassed = false;
    std::vector<host::ParameterPlace> places;

    Section(uint64_t channel, int slot)
    {
        const std::optional<host::Slot> s = channel ? host::readSlot(channel, slot) : std::nullopt;
        if (!s || !s->device) return;
        device = s->device;
        bypassed = host::slotBypassed(channel, slot).value_or(false);
        places = host::parametersOf(device);
    }
    const host::ParameterPlace* place(const char* cubase) const
    {
        const std::optional<uint32_t> param = host::parameterCalled(device, cubase);
        const auto p = std::find_if(places.begin(), places.end(), [&](const host::ParameterPlace& x) { return param && x.param == *param; });
        return p == places.end() ? nullptr : &*p;
    }
    double value(const char* cubase) const
    {
        const host::ParameterPlace* p = place(cubase);
        return p ? host::readParameter(*p).value.value_or(0) : 0;
    }
    bool on(const char* cubase) const { return value(cubase) > 0.5; }
    Words text(const char* cubase) const
    {
        const host::ParameterPlace* p = place(cubase);
        return p ? shownAs(*p, value(cubase)) : Words();
    }
};

void add(Words& all, const Words& what) { all = all.empty() ? what : say(texts::kPair, all, what); }

Words eqText(const Section& eq)
{
    Words all;
    for (int b = 1; b <= 4; ++b) {
        const std::string band = "band" + std::to_string(b) + ':';
        if (!eq.on((band + "on").c_str())) continue;
        Words one;
        for (const char* key : { "type", "freq", "gain" }) add(one, eq.text((band + key).c_str()));
        add(all, say("{0}: {1}", say("Band {0}", b), one));
    }
    if (eq.bypassed) add(all, say("Bypass"));
    return all.empty() ? say("Off") : all;
}
Words preText(const Section& pre)
{
    Words all;
    const host::ParameterPlace* gain = pre.place("inputGain");
    if (gain && pre.text("inputGain").en().find_first_of("123456789") != std::string::npos) add(all, say("Gain") + Words(" ") + pre.text("inputGain"));
    if (pre.on("inputPhase")) add(all, say("Phase"));
    if (pre.on("lowCutOn")) add(all, say("Low Cut") + Words(" ") + pre.text("lowCutFreq"));
    if (pre.on("highCutOn")) add(all, say("High Cut") + Words(" ") + pre.text("highCutFreq"));
    if (pre.bypassed) add(all, say("Bypass"));
    return all.empty() ? say("Off") : all;
}

// The values of a section that make a difference: what belongs to a band or a cut that is off in both is not heard.
std::vector<StripValue> valuesOf(const Section& from, const Section& to, int slot)
{
    std::set<uint32_t> silent;
    const auto off = [&](const std::string& sw, std::initializer_list<std::string> with) {
        if (from.on(sw.c_str()) || to.on(sw.c_str())) return;
        for (const std::string& key : with)
            if (const host::ParameterPlace* p = from.place(key.c_str())) silent.insert(p->param);
    };
    if (slot == host::kEqSlot) {
        for (int b = 1; b <= 4; ++b) {
            const std::string band = "band" + std::to_string(b) + ':', invert = "Invert " + std::to_string(b);
            off(band + "on", { band + "type", band + "freq", band + "gain", band + "q" });
            if (!from.on((band + "on").c_str()))
                for (const host::ParameterPlace& p : from.places)
                    if (p.paramName == invert) silent.insert(p.param);
        }
    } else {
        off("lowCutOn", { "lowCutFreq", "lowCutSlope" });
        off("highCutOn", { "highCutFreq", "highCutSlope" });
    }
    std::vector<StripValue> values;
    for (const host::ParameterPlace& p : from.places) {
        if (p.readOnly || p.hidden || p.paramName == "Reset" || p.paramName == "Invert All" || silent.contains(p.param)) continue;
        const std::optional<double> v = p.bypass ? std::optional(from.bypassed ? 1.0 : 0.0) : host::readParameter(p).value;
        if (v) values.push_back({ .param = p.param, .bypass = p.bypass, .label = p.paramName, .wanted = *v });
    }
    return values;
}

bool copySection(Copying& c, int slot)
{
    const Section from(c.source, slot), to(c.target, slot);
    if (!from.device || (c.target && !to.device)) return c.stop("no_strip", lacks(*c.to, "EQ and no channel strip"));
    std::vector<StripValue> values = valuesOf(from, to, slot);
    if (auto no = settle(c.to, slot, to.device, c.target ? to.places : from.places, values, c.draft)) return c.take(std::move(*no));
    const Words wanted = slot == host::kEqSlot ? eqText(from) : preText(from), old = !c.target ? Words() : slot == host::kEqSlot ? eqText(to) : preText(to);
    if (values.empty() || (!c.target && wanted == say("Off"))) return true;
    edit::Description d;
    d.replaces = c.target != 0;
    d.noun = slot == host::kEqSlot ? say("EQ") : say("Pre section");
    d.target = { c.to->label, slotName(slot) };
    d.old.text = old == wanted ? listed(values, to.places, true) : old;
    d.wanted.text = old == wanted ? listed(values, to.places, false) : wanted;
    if (c.to->made) d.needs = { c.to->step };
    return c.take({ valuesStep({ c.to, slot, {}, false, std::move(values), slot == host::kEqSlot ? [](uint64_t channel) { return eqText({ channel, host::kEqSlot }); } : [](uint64_t channel) { return preText({ channel, host::kPreSlot }); } }, std::move(d)) });
}

std::string nameFor(const host::Destination& d)
{
    const uint64_t track = d.channel ? host::trackOf(d.channel) : 0;
    return track ? host::trackId(track) : d.name;
}

bool copySends(Copying& c)
{
    for (int i = 0, n = host::sendCount(c.source); i < n; ++i) {
        using Kind = host::Destination::Kind;
        const std::optional<host::Send> from = host::readSend(c.source, i), to = c.target ? host::readSend(c.target, i) : std::nullopt;
        if (!from) return c.stop("unreadable", "Cubase does not say what send " + std::to_string(i + 1) + " of \"" + c.from->name + "\" is set to.");
        const bool goes = from->to.kind != Kind::None;
        if (!goes && (!to || to->to.kind == Kind::None)) continue;
        Json args = Json::object().set("track", c.ref).set("send", i + 1).set("to", goes ? nameFor(from->to) : "none");
        if (goes) args.set("level", from->text).set("on", from->on).set("pre", from->pre);
        if (!c.take(sendSet(args, c.draft))) return false;
    }
    return true;
}
bool copyOutput(Copying& c)
{
    const std::optional<host::Destination> from = host::outputOf(c.source);
    if (!from) return c.stop("no_output", lacks(*c.from, "output to choose"));
    return c.take(outputSet(Json::object().set("track", c.ref).set("to", from->kind == host::Destination::Kind::None ? "none" : nameFor(*from)), c.draft));
}
bool copyMix(Copying& c, host::MixValue which, const char* key)
{
    host::MixState now;
    if (host::readMix(c.source, which, now) != host::MixRead::Ok) return c.stop("unreadable", std::string("The ") + key + " of \"" + c.from->name + "\" is not one number.");
    return c.take(mixSet(Json::object().set("track", c.ref).set(key, now.text), c.draft));
}

bool copyPart(Copying& c, std::string_view part)
{
    if (part == "inserts") return copyInserts(c);
    if (part == "strip") return copyStrip(c);
    if (part == "eq") return copySection(c, host::kEqSlot);
    if (part == "pre") return copySection(c, host::kPreSlot);
    if (part == "sends") return copySends(c);
    if (part == "output") return copyOutput(c);
    return part == "volume" ? copyMix(c, host::MixValue::Volume, "volume") : copyMix(c, host::MixValue::Pan, "pan");
}

// An earlier step of the task writes to the channel: what is read of it now is not what it will be. By how the steps name what they claim.
bool changesBefore(const ThingRef& track, uint64_t channel, const TaskDraft& draft)
{
    std::set<std::string> devices;
    std::vector<int> slots = host::stripPlaces(channel);
    slots.push_back(host::kPreSlot);
    for (int i = 0; i < host::insertSlots(channel); ++i) slots.push_back(i);
    for (const int slot : slots)
        if (const std::optional<host::Slot> s = host::readSlot(channel, slot); s && s->device) devices.insert(std::to_string(s->device));
    const std::set<std::string> claims = draft.claims();
    return std::any_of(claims.begin(), claims.end(), [&](const std::string& claim) {
        std::istringstream in(claim);
        std::string word, second, last;
        in >> word >> second;
        for (last = second; in >> last;) {}
        if (word == "parameter" || word == "sound") return devices.contains(second);
        return last == keyOf(track) || last == std::to_string(channel);
    });
}

Json listed(const std::vector<std::string>& names)
{
    Json all = Json::array();
    for (const std::string& n : names) all.push(n);
    return all;
}

} // namespace

MadeStep channelCopy(const Json& args, TaskDraft& draft)
{
    const Json &to = args["to"], &what = args["what"];
    if (args["from"].str().empty() || to.items().empty()) return noStep("bad_step", "It needs \"from\", a track, and \"to\", a list of tracks.");
    std::set<std::string> parts;
    for (const Json& p : what.items()) {
        if (std::none_of(std::begin(kParts), std::end(kParts), [&](const char* k) { return p.str() == k; }))
            return noStep("bad_step", "\"what\" is a list of \"inserts\", \"eq\", \"strip\", \"pre\", \"sends\", \"output\", \"volume\" and \"pan\".");
        parts.insert(p.str());
    }
    if (parts.empty()) parts = kUsual;
    if (const std::string why = cannotChain().empty() ? host::stripMissing() : host::chainMissing(); !why.empty()) return noStep("unavailable", "This cannot be done here: " + why + '.');
    const Meant from = trackMeant(args["from"].str(), draft);
    if (!from.thing) return noStep(from.reason, from.why);
    if (from.thing->made) return noStep("bad_step", '"' + from.thing->name + "\" is made by this task, so there is nothing to copy yet.");
    const uint64_t source = channelNow(*from.thing);
    if (!host::insertSlots(source)) return noStep("no_strip", lacks(*from.thing, "inserts, EQ or channel strip"));
    if (changesBefore(from.thing, source, draft)) return noStep("after_change", "An earlier step of this task changes \"" + from.thing->name + "\". Copy it in a second task, or before that step.");

    const size_t first = draft.step;
    std::vector<MadeStep> all;
    std::vector<std::string> sideChained, missing;
    std::set<ThingRef> seen = { from.thing };
    for (const Json& ref : to.items()) {
        const Meant track = trackMeant(ref.str(), draft);
        if (!track.thing) return noStep(track.reason, track.why);
        const ThingRef& t = track.thing;
        if (!seen.insert(t).second) return noStep("bad_step", '"' + t->name + "\" is in it twice.");
        const uint64_t target = t->made ? 0 : channelNow(*t);
        if (t->made ? !kindOf(t->type)->signal : !host::insertSlots(target)) return noStep("no_strip", lacks(*t, "inserts, EQ or channel strip"));
        Copying c{ from.thing, source, t, target, ref.str(), draft, first + all.size() };
        for (const char* part : kParts)
            if (parts.contains(part) && !copyPart(c, part)) return std::move(*c.no);
        std::move(c.made.begin(), c.made.end(), std::back_inserter(all));
        sideChained = std::move(c.sideChained);
        missing = std::move(c.missing);
    }
    if (all.empty()) return noStep("no_change", "All of that is on the other channel like on \"" + from.thing->name + "\" already.");
    MadeStep made = std::move(all.front());
    all.erase(all.begin());
    made.rest = std::move(all);
    if (!sideChained.empty() || !missing.empty()) {
        if (made.notes.isNull()) made.notes = Json::object();
        if (!sideChained.empty()) made.notes.set("side_chain_not_copied", listed(sideChained));
        if (!missing.empty()) made.notes.set("not_installed", listed(missing));
    }
    return made;
}

} // namespace cunductor::requests
