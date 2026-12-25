// {"kind":"insert.add","track":"t-..","effect":"Plain EQ","slot":2}
#include <algorithm>

#include "chain_step.h"
#include "list.h"
#include "slot_step.h"

namespace cunductor::requests {
namespace {

constexpr int kSlotsOfNew = 16;             // of a track that is still to be made: as many as Cubase gives every channel

} // namespace

MadeStep insertAdd(const Json& args, TaskDraft& draft)
{
    const std::string& on = args["track"].str();
    if (on.empty() || args["effect"].str().empty() || !(args["slot"].isNull() || args["slot"].isInt())) return noStep("bad_step", "It needs \"track\" and \"effect\"; \"slot\" is a number from 1.");
    if (const std::string why = cannotChain(); !why.empty()) return noStep("unavailable", why);
    const Meant track = trackMeant(on, draft);
    if (!track.thing) return noStep(track.reason, track.why);
    const ThingRef& t = track.thing;
    if (auto no = afterMove(t, draft)) return std::move(*no);
    const uint64_t channel = t->made ? 0 : channelNow(*t);
    const int slots = !t->made ? host::insertSlots(channel) : kindOf(t->type)->signal ? kSlotsOfNew : 0;
    if (!slots) return noStep("no_slot", lacks(*t, "inserts for plug-ins"));
    const PluginMeant plugin = pluginMeant(args["effect"].str(), false);
    if (!plugin.plugin) {
        MadeStep none = noStep(plugin.reason, plugin.why);
        none.choices = plugin.choices;
        return none;
    }
    const host::InstalledPlugin& p = *plugin.plugin;
    if (p.off) return noStep("plugin_off", '"' + p.name + "\" is switched off in Cubase's Plug-in Manager.");

    const auto takes = [&](int slot) {
        const std::optional<host::Slot> s = channel ? host::readSlot(channel, slot) : std::optional<host::Slot>(host::Slot{});
        return s && !s->device && draft.claim("slot " + std::to_string(slot) + ' ' + keyOf(t));
    };
    int slot = 0;
    if (args["slot"].isInt()) {
        slot = (int)std::clamp<int64_t>(args["slot"].intOr(0), 0, slots + 1) - 1;
        if (slot < 0 || slot >= slots) return noStep("no_slot", "The track has the insert slots 1 to " + std::to_string(slots) + '.');
        if (!takes(slot)) return noStep("slot_taken", "There is a plug-in in that slot already, or an earlier step puts one there. Leave \"slot\" out for the first empty one, or use insert.replace.");
    } else {
        while (slot < slots && !takes(slot)) ++slot;
        if (slot == slots) return noStep("no_slot", "All " + std::to_string(slots) + " insert slots of the track are in use.");
    }
    const auto plug = std::make_shared<Plug>(Plug{ t, slot, 0, p.identity, p.name, draft.step, true });
    t->effect = true;
    draft.touches(t);
    return { slotStep({ plug, {}, nullptr }), [plug] { showWindow(*plug); }, [plug] { return host::pluginId(deviceNow(*plug)); }, {}, {}, {}, {} };
}

} // namespace cunductor::requests
