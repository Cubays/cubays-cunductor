// "plugin": the parameters of one plug-in, or one of them with its scale.
//   args {"plugin":"p-..","find":"cutoff","first":1,"max":50,"all":false}      or      {"plugin":"p-..","parameter":123}
#include <algorithm>
#include <cmath>

#include "cunductor/host.h"
#include "curve_read.h"
#include "list.h"
#include "messages_of.h"
#include "read_replies.h"
#include "steps/modulated_value.h"

namespace cunductor::requests {
namespace {

// Far finer than any control, and a tenth of the length in the answer.
double rounded(double v) { return std::round(v * 1e6) / 1e6; }

Json known(const std::optional<bool>& b) { return b ? Json(*b) : Json(); }

} // namespace

Json pluginResult(const host::PluginDetails& d)
{
    Json list = Json::array();
    for (const host::Parameter& p : d.params) {
        Json j = Json::object().set("id", (int64_t)p.id).set("name", p.name).set("value", rounded(p.value)).set("text", p.text);
        if (p.steps) j.set("steps", p.steps);
        if (p.readOnly) j.set("read_only", true);
        if (p.modulated) j.set("modulated", true);
        list.push(std::move(j));
    }
    Json out = Json::object().set("plugin", Json::object().set("id", d.id).set("name", d.name));
    out.set("track", d.track ? toJson(messageOf(*d.track)) : Json());
    out.set("automation", Json::object().set("read", known(d.automationRead)).set("write", known(d.automationWrite)));
    out.set("total", d.total).set("matching", d.matching).set("left_out", d.leftOut);
    out.set("next", d.next ? Json(d.next) : Json()).set("parameters", std::move(list));
    if (!d.scale.empty()) {
        Json scale = Json::array();
        for (const auto& [v, text] : d.scale) scale.push(Json::array().push(rounded(v)).push(text));
        out.set("scale", std::move(scale));
    }
    return out;
}

Work plugin(const Request& r)
{
    host::PluginQuery q;
    q.id = r.args["plugin"].str();
    q.find = r.args["find"].str();
    q.first = (int)std::clamp<int64_t>(r.args["first"].intOr(1), 1, 1000000);
    q.max = (int)std::clamp<int64_t>(r.args["max"].intOr(q.max), 1, 200);
    q.all = r.args["all"].boolOr(false);
    if (r.args["parameter"].isInt()) q.param = (uint32_t)r.args["parameter"].intOr(0);
    const std::optional<uint32_t> one = q.param;
    const bool whole = !one && q.find.empty() && q.first == 1;
    return [reader = host::PluginReader(std::move(q)), id = r.args["plugin"].str(), one, whole, turns = 0]() mutable -> std::optional<Reply> {
        ++turns;
        const host::Turn t = reader.turn();
        if (t == host::Turn::Again) return std::nullopt;
        const host::PluginDetails& d = reader.result();
        host::log("plugin: " + (t == host::Turn::Done ? std::to_string(d.params.size()) + " of " + std::to_string(d.total) + " parameter(s)" : refusalOf(t)) +
                  " in " + std::to_string(turns) + " turn(s)");
        if (t != host::Turn::Done) return Reply::refused(refusalOf(t));
        Json out = pluginResult(d);
        curvesOntoParameters(out, id);
        if (host::ParameterPlace p; whole && host::findPlugin(id, p) == host::Found::Yes)
            if (Json own = quickControlsRead(p.plugin, false); !own.items().empty()) out.set("quick_controls", std::move(own));
        if (host::ParameterPlace place; one && host::findParameter(id, *one, place) == host::Found::Yes) {
            host::Bars bars;
            if (Json curve = parameterCurve(place, bars); !curve.isNull()) out.set("curve", std::move(curve));
        }
        return Reply::good(std::move(out));
    };
}

} // namespace cunductor::requests
