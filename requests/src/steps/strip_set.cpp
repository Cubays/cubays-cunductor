// {"kind":"strip.set","track":"t-..","place":"compressor","module":"Tube Compressor","values":[["Drive","2 dB"],["Mix","40 %"]]}
// also "module":"none", "bypass":true
#include <algorithm>

#include "chain_step.h"
#include "cunductor/strip.h"
#include "cunductor/texts.h"
#include "list.h"
#include "named_values.h"
#include "slot_step.h"
#include "strip_modules.h"
#include "strip_names.h"
#include "strip_values.h"

namespace cunductor::requests {
namespace {

struct ModuleMeant {
    const StripPlace* place = nullptr;
    std::optional<host::InstalledPlugin> module;    // none = it is not said, or "none"
    const char* reason = "";        // without a place
    std::string why;
    Json choices;
};
ModuleMeant moduleMeant(const Json& args)
{
    const std::string &word = args["place"].str(), &name = args["module"].str();
    ModuleMeant m;
    if (!word.empty() && (!(m.place = placeNamed(word)) || host::stripModules(m.place->slot).empty()))
        return { nullptr, {}, "no_such_place", "\"place\" is " + std::string(kPlaceWords) + ". The EQ is set with eq.set, the Pre section with pre.set.", {} };
    if (name.empty() || name == "none") return m.place ? m : ModuleMeant{ nullptr, {}, "bad_step", "Say which place of the strip: \"place\" is " + std::string(kPlaceWords) + '.', {} };
    Json choices = Json::array();
    for (const StripPlace& p : { *placeNamed("gate"), *placeNamed("compressor"), *placeNamed("tools"), *placeNamed("saturation"), *placeNamed("limiter") }) {
        if (m.place && m.place->slot != p.slot) continue;
        for (const host::InstalledPlugin& i : host::stripModules(p.slot)) {
            choices.push(i.name);
            if (alikeNames(i.name, name)) return { placeAt(p.slot), i, {}, {}, {} };
        }
    }
    return { nullptr, {}, "no_such_module", "The channel strip has no module \"" + name + "\"" + (m.place ? " for that place" : "") + ". \"choices\" has those there are.", std::move(choices) };
}

} // namespace

MadeStep stripSet(const Json& args, TaskDraft& draft)
{
    const std::string& name = args["module"].str();
    const bool bypassed = args["bypass"].boolOr(false), out = name == "none";
    NamedValues asked;
    if (const std::string why = readNamed(args["values"], asked); !why.empty()) return noStep("bad_step", why);
    if (args["track"].str().empty() || (name.empty() && asked.empty() && !args["bypass"].isBool()))
        return noStep("bad_step", "It needs \"track\" and at least one of \"module\", \"values\" and \"bypass\".");
    if (out && (!asked.empty() || args["bypass"].isBool())) return noStep("bad_step", "With \"module\": \"none\" there is nothing left to set.");
    if (const std::string why = host::stripMissing(); !why.empty()) return noStep("unavailable", "This cannot be done here: " + why + '.');
    const Meant meant = trackMeant(args["track"].str(), draft);
    if (!meant.thing) return noStep(meant.reason, meant.why);
    const ThingRef& track = meant.thing;
    const ModuleMeant m = moduleMeant(args);
    if (!m.place) {
        MadeStep no = noStep(m.reason, m.why);
        no.choices = m.choices;
        return no;
    }
    const int slot = m.place->slot;
    std::optional<host::Slot> now = track->made ? std::nullopt : host::readSlot(channelNow(*track), slot);
    if (track->made ? !kindOf(track->type)->signal : !now) return noStep("no_strip", lacks(*track, "channel strip"));
    if (!now) now = host::Slot{};
    const std::string place = "slot " + std::to_string(slot) + ' ' + keyOf(track);
    if (draft.claimed(place)) return noStep("twice", "An earlier step of this task changes the module of this place already: put everything about it into one step.");

    MadeStep made;
    std::string identity = now->identity;
    const bool loads = m.module && m.module->identity != now->identity;
    std::vector<StripValue> values;
    if (loads) {
        // Everything is checked before the first write, and the module itself can only be asked once it is there.
        if (auto no = namedForNew(moduleCalled(m.module->name), asked, values)) return std::move(*no);
    } else if (!out && !now->device) {
        MadeStep no = noStep("empty_place", "No module is loaded at that place of the strip. Say which one with \"module\".");
        no.choices = Json::array();
        for (const host::InstalledPlugin& i : host::stripModules(slot)) no.choices.push(i.name);
        return no;
    }
    draft.touches(track);
    if (loads || out) {
        if (out && !now->device) return noStep("no_change", "There is no module at that place of the strip.");
        draft.claim(place);
        if (now->device) markTakenOut(now->device, draft);
        const auto plug = std::make_shared<Plug>(Plug{ track, slot, 0, out ? "" : m.module->identity, out ? "" : m.module->name, draft.step, true });
        made.step = slotStep({ .plug = plug, .old = *now, .start = { .bypassed = bypassed } });
        if (!out) made.id = [plug] { return host::pluginId(deviceNow(*plug)); };
        if (asked.empty()) return made;
        identity = m.module->identity;
    } else if (takenOut(now->device, draft)) {
        return noStep("twice", "An earlier step of this task takes this module out.");
    }

    const std::vector<host::ParameterPlace> all = loads ? std::vector<host::ParameterPlace>() : host::parametersOf(now->device);
    if (!loads) {
        if (auto no = namedOf(now->name, all, asked, args["bypass"], values)) return std::move(*no);
        if (auto no = settle(track, slot, now->device, all, values, draft)) return std::move(*no);
        if (values.empty()) return noStep("no_change", '"' + now->name + "\" is set like that already.");
    }

    MadeStep sets = namedStep({ track, slot, identity, loads, std::move(values) }, all, say("strip module"), { track->label, m.place->shown(), loads ? m.module->name : now->name }, draft);
    if (!loads) return sets;
    made.rest.push_back(std::move(sets));
    return made;
}

} // namespace cunductor::requests
