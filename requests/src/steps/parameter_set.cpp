// {"kind":"parameter.set","plugin":"p-..","parameter":123,"to":"-6 dB"}      or      "to_value":0.5 instead of "to"
#include <cmath>

#include "cunductor/host.h"
#include "cunductor/messages.h"
#include "curve_read.h"
#include "list.h"
#include "names.h"
#include "parameter_step.h"
#include "plug.h"
#include "under_curve.h"

namespace cunductor::requests {

MadeStep parameterSet(const Json& args, TaskDraft& draft)
{
    const std::string& plugin = args["plugin"].str();
    const Json& id = args["parameter"];
    const bool asText = args["to"].isString(), asValue = args["to_value"].isNumber();
    if (plugin.empty() || !id.isInt() || id.intOr(-1) < 0 || id.intOr(-1) > UINT32_MAX || asText == asValue)
        return noStep("bad_step", "It needs \"plugin\", \"parameter\" and one of \"to\" and \"to_value\".");

    if (plugin.starts_with('$'))
        return draft.named(plugin) ? noStep("no_plugin_yet", '"' + plugin + "\" is made by this task, so its plug-ins have no id yet. Set their parameters in a second task.")
                                   : noStep("unknown_name", "No earlier step of this task makes something with \"as\": \"" + plugin + "\".");

    host::ParameterPlace p;
    switch (host::findParameter(plugin, (uint32_t)id.intOr(0), p)) {
    case host::Found::Yes: break;
    case host::Found::UnknownId: return noStep(code::unknownId, "There is no plug-in with that id.");
    case host::Found::OldId: return noStep(code::oldId, "The plug-in's id is from before a project switch or a reload.");
    case host::Found::Gone: return noStep(code::gone, "The plug-in was removed or replaced.");
    case host::Found::NoParam: return noStep("no_such_parameter", "This plug-in has no parameter with that id.");
    }
    if (p.readOnly) return noStep("shown_only", "The plug-in only shows this value, it cannot be set.");
    if (!draft.claim("parameter " + std::to_string(p.plugin) + ' ' + std::to_string(p.param)))
        return noStep("twice", "An earlier step of this task sets the same parameter already.");
    if (curveMoves({ host::CurveKind::Parameter, 0, p.plugin, 0, p.param })) return noStep("automation_holds", heldBy(draft, valueKey(p.plugin, p.param), "A curve moves this parameter."));
    const host::ParameterState now = host::readParameter(p);
    if (!now.there) return noStep(code::gone, "The plug-in was removed or replaced.");
    if (!now.value) return noStep("unreadable", "The plug-in does not say what the value is now.");

    double wanted = args["to_value"].numberOr(0);
    if (asText) {
        const host::TextValue v = host::valueForText(p, args["to"].str());
        if (!v.value) {
            MadeStep none = noStep("no_such_value", "The plug-in does not show that value. \"choices\" has values it shows.");
            none.choices = Json::array();
            for (const auto& [value, text] : v.choices) none.choices.push(Json::array().push(value).push(text));
            return none;
        }
        wanted = *v.value;
    } else if (!(wanted >= 0 && wanted <= 1)) {
        return noStep("bad_value", "\"to_value\" goes from 0 to 1.");
    } else if (p.steps > 0) {
        wanted = std::round(wanted * p.steps) / p.steps;
    }
    if (std::fabs(*now.value - wanted) < 1e-6) {
        if (auto no = curveBefore(draft, valueKey(p.plugin, p.param))) return std::move(*no);
        if (takenOut(p.plugin, draft) || draft.claimed("sound " + std::to_string(p.plugin)) || draft.deletedTracks.count(p.track))
            return noStep("twice", "An earlier step of this task takes this plug-in away or changes its settings: set the parameter in a second task.");
        draft.wants(valueKey(p.plugin, p.param));
        return noStep("no_change", "The parameter has that value already.");
    }
    draft.sets(valueKey(p.plugin, p.param));
    draft.touchesPlugin(p.plugin);
    return { parameterStep(p, trackLabel(p.trackName, draft.tracks().spot(p.track)), pluginLabel(p), *now.value, wanted), [p, visit = host::visit()]() mutable { if (visit == host::visit() || host::findAgain(p)) host::showEditor(p); }, {}, {}, {}, {} };
}

} // namespace cunductor::requests
