// {"kind":"instrument.set","track":"$bass","instrument":"Vital","sound":"s-.."}
#include "chain_step.h"
#include "list.h"
#include "slot_step.h"

namespace cunductor::requests {

MadeStep instrumentSet(const Json& args, TaskDraft& draft)
{
    const std::string& on = args["track"].str();
    if (on.empty() || args["instrument"].str().empty()) return noStep("bad_step", "It needs \"track\" and \"instrument\".");
    if (const std::string why = cannotChain(); !why.empty()) return noStep("unavailable", why);
    const Meant track = trackMeant(on, draft);
    if (!track.thing) return noStep(track.reason, track.why);
    const ThingRef& t = track.thing;
    const std::optional<host::Slot> now = t->made ? std::optional<host::Slot>(host::Slot{}) : host::readSlot(channelNow(*t), host::kInstrumentSlot);
    if (!now || (t->made && t->type != "instrument")) return noStep("no_slot", "Only an instrument track has a place for an instrument, and this is none. Make one with track.create.");

    const PluginMeant plugin = pluginMeant(args["instrument"].str(), true);
    if (!plugin.plugin) {
        MadeStep none = noStep(plugin.reason, plugin.why);
        none.choices = plugin.choices;
        return none;
    }
    const host::InstalledPlugin& p = *plugin.plugin;
    if (p.off) return noStep("plugin_off", '"' + p.name + "\" is switched off in Cubase's Plug-in Manager.");
    if (now->identity == p.identity) {      // what it plays is another matter
        if (draft.claimed("slot -1 " + keyOf(t))) return noStep("twice", "An earlier step of this task puts another instrument on this track.");
        return args["sound"].isNull() ? noStep("no_change", '"' + p.name + "\" is on that track already.") : soundSet(Json::object().set("track", on).set("sound", args["sound"]), draft);
    }
    SoundMeant sound;
    if (!args["sound"].isNull())
        if (sound = soundMeant(args["sound"].str(), p.identity, p.name); !sound.sound) return noStep(sound.reason, sound.why);
    if (!draft.claim("slot -1 " + keyOf(t))) return noStep("twice", "An earlier step of this task puts an instrument on this track already.");
    if (now->device) markTakenOut(now->device, draft);

    const auto plug = std::make_shared<Plug>(Plug{ t, host::kInstrumentSlot, 0, p.identity, p.name, draft.step, true });
    t->instrument = plug;
    draft.touches(t);
    return { slotStep({ plug, *now, sound.sound }), {}, [plug] { return host::pluginId(deviceNow(*plug)); }, {}, {}, {}, {} };
}

} // namespace cunductor::requests
