// {"kind":"modulator.add","track":"t-..","modulator":"LFO","values":[["Note","2"]],"moves":[{"plugin":"p-..","parameter":12,"depth":30}]}
// {"kind":"modulator.set","modulator":"p-..","values":[["Note","1/4"]],"bypass":true}, {"kind":"modulator.remove","modulator":"p-.."}
#include <algorithm>

#include "chain_step.h"
#include "cunductor/modulation.h"
#include "cunductor/plugin_state.h"
#include "cunductor/texts.h"
#include "list.h"
#include "modulation_step.h"
#include "modulator_kinds.h"
#include "named_values.h"
#include "slot_step.h"
#include "strip_names.h"

namespace cunductor::requests {
namespace {

constexpr int kSlotsOfNew = 8;              // of a track that is still to be made: as many as Cubase gives every channel

std::string cannot()
{
    const std::string why = host::modulatorsMissing();
    return why.empty() ? why : "This cannot be done here: " + why + '.';
}

} // namespace

MadeStep modulatorAdd(const Json& args, TaskDraft& draft)
{
    const std::string &on = args["track"].str(), &name = args["modulator"].str();
    NamedValues asked;
    if (on.empty() || name.empty()) return noStep("bad_step", "It needs \"track\" and \"modulator\".");
    if (const std::string why = readNamed(args["values"], asked); !why.empty()) return noStep("bad_step", why);
    if (const std::string why = cannot(); !why.empty()) return noStep("unavailable", why);
    const Meant meant = trackMeant(on, draft);
    if (!meant.thing) return noStep(meant.reason, meant.why);
    const ThingRef& track = meant.thing;
    const uint64_t channel = track->made ? 0 : channelNow(*track);
    const int slots = !track->made ? host::modulatorSlots(channel) : kindOf(track->type)->signal ? kSlotsOfNew : 0;
    if (!slots) return noStep("no_slot", lacks(*track, "modulators"));
    const std::vector<host::InstalledPlugin> kinds = host::modulatorKinds();
    const auto kind = std::find_if(kinds.begin(), kinds.end(), [&](const host::InstalledPlugin& k) { return alikeNames(k.name, name); });
    if (kind == kinds.end()) {
        MadeStep no = noStep("no_such_modulator", "Cubase has no modulator \"" + name + "\". \"choices\" has those there are.");
        no.choices = Json::array();
        for (const host::InstalledPlugin& k : kinds) no.choices.push(k.name);
        return no;
    }
    std::vector<StripValue> values;
    if (auto no = namedForNew(modulatorCalled(kind->name), asked, values)) return std::move(*no);

    int slot = host::kModulatorSlot;
    const auto takes = [&](int at) {
        const std::optional<host::Slot> s = channel ? host::readSlot(channel, at) : std::optional<host::Slot>(host::Slot{});
        return s && !s->device && draft.claim("slot " + std::to_string(at) + ' ' + keyOf(track));
    };
    while (slot < host::kModulatorSlot + slots && !takes(slot)) ++slot;
    if (slot == host::kModulatorSlot + slots) return noStep("no_slot", "A track has " + std::to_string(slots) + " modulators at most, and they are all in use.");

    const auto plug = std::make_shared<Plug>(Plug{ track, slot, 0, kind->identity, kind->name, draft.step, true });
    std::vector<MadeStep> rest;
    if (!values.empty()) rest.push_back(namedStep({ track, slot, kind->identity, true, std::move(values) }, {}, say("modulator"), { track->label, slotName(slot), kind->name }, draft));
    if (auto no = modulationsOfNew(args["moves"], plug, draft, rest)) return std::move(*no);
    draft.touches(track);
    MadeStep made{ slotStep({ .plug = plug, .start = { .bypassed = args["bypass"].boolOr(false) } }), [track] { if (atHand(*track)) host::showModulators(track->handle); }, [plug] { return host::pluginId(deviceNow(*plug)); } };
    if (const char* window = onlyInWindow(kind->name)) made.notes = Json::object().set("in_window", window);
    made.rest = std::move(rest);
    return made;
}

MadeStep modulatorSet(const Json& args, TaskDraft& draft)
{
    NamedValues asked;
    if (const std::string why = readNamed(args["values"], asked); !why.empty()) return noStep("bad_step", why);
    if (args["modulator"].str().empty() || (asked.empty() && !args["bypass"].isBool())) return noStep("bad_step", "It needs \"modulator\" and \"values\" or \"bypass\".");
    if (const std::string why = cannot(); !why.empty()) return noStep("unavailable", why);
    const InsertMeant m = modulatorMeant(args["modulator"].str(), draft, false);
    if (!m.plug) return noStep(m.reason, m.why);
    const Plug& plug = *m.plug;
    if (takenOut(plug.device, draft)) return noStep("twice", "An earlier step of this task takes this modulator out.");
    const std::vector<host::ParameterPlace> all = host::parametersOf(plug.device);
    std::vector<StripValue> values;
    if (auto no = namedOf(plug.name, all, asked, args["bypass"], values)) return std::move(*no);
    if (auto no = settle(plug.track, plug.slot, plug.device, all, values, draft)) return std::move(*no);
    if (values.empty()) return noStep("no_change", '"' + plug.name + "\" is set like that already.");
    draft.touches(plug.track);
    MadeStep made = namedStep({ plug.track, plug.slot, plug.identity, false, std::move(values) }, all, say("modulator"), { plug.track->label, m.label }, draft);
    made.open = [track = plug.track] { if (atHand(*track)) host::showModulators(track->handle); };
    return made;
}

MadeStep modulatorRemove(const Json& args, TaskDraft& draft)
{
    if (args["modulator"].str().empty()) return noStep("bad_step", "It needs \"modulator\".");
    if (const std::string why = cannot(); !why.empty()) return noStep("unavailable", why);
    const InsertMeant old = modulatorMeant(args["modulator"].str(), draft, true);
    if (!old.plug) return noStep(old.reason, old.why);
    markTakenOut(old.plug->device, draft);
    draft.touches(old.plug->track);
    return { slotStep({ .plug = std::make_shared<Plug>(Plug{ old.plug->track, old.plug->slot }), .old = old.now }) };
}

} // namespace cunductor::requests
