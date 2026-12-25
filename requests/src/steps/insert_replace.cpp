// {"kind":"insert.replace","plugin":"p-..","effect":"Plain EQ"}
#include "chain_step.h"
#include "list.h"
#include "slot_step.h"

namespace cunductor::requests {

MadeStep insertReplace(const Json& args, TaskDraft& draft)
{
    if (args["plugin"].str().empty() || args["effect"].str().empty()) return noStep("bad_step", "It needs \"plugin\" and \"effect\".");
    if (const std::string why = cannotChain(); !why.empty()) return noStep("unavailable", why);
    const InsertMeant old = insertMeant(args["plugin"].str(), draft);
    if (!old.plug) return noStep(old.reason, old.why);
    if (auto no = afterMove(old.plug->track, draft)) return std::move(*no);
    markTakenOut(old.plug->device, draft);
    const PluginMeant plugin = pluginMeant(args["effect"].str(), false);
    if (!plugin.plugin) {
        MadeStep none = noStep(plugin.reason, plugin.why);
        none.choices = plugin.choices;
        return none;
    }
    const host::InstalledPlugin& p = *plugin.plugin;
    if (p.off) return noStep("plugin_off", '"' + p.name + "\" is switched off in Cubase's Plug-in Manager.");
    if (p.identity == old.now.identity) return noStep("no_change", '"' + p.name + "\" is in that slot already.");
    const auto plug = std::make_shared<Plug>(Plug{ old.plug->track, old.plug->slot, 0, p.identity, p.name, draft.step, true });
    draft.touches(old.plug->track);
    return { slotStep({ plug, old.now, nullptr }), [plug] { showWindow(*plug); }, [plug] { return host::pluginId(deviceNow(*plug)); }, {}, {}, {}, {} };
}

} // namespace cunductor::requests
