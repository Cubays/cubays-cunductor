#include "modulated_value.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "chain_step.h"
#include "cunductor/counted.h"
#include "cunductor/messages.h"
#include "cunductor/mixer.h"
#include "cunductor/parameter.h"
#include "cunductor/plugin_state.h"
#include "cunductor/routing.h"
#include "cunductor/song_track.h"
#include "cunductor/texts.h"
#include "names.h"

namespace cunductor::requests {
namespace {

using Kind = host::ModulatedValue::Kind;

constexpr int kSendsOfNew = 8;              // of a track that is still to be made
constexpr char kMeans[] = "Which value is \"plugin\" with \"parameter\", or \"value\": \"volume\", \"pan\" or \"send\", a send with \"send\": its number from 1.";

} // namespace

std::string ModulationTarget::key() const { return std::to_string((int)kind) + ' ' + (plug ? std::to_string(plug->device) : keyOf(track)) + ' ' + std::to_string(number); }

std::optional<host::ModulatedValue> ModulationTarget::now() const
{
    const uint64_t device = plug ? deviceNow(*plug) : channelNow(*track);
    return device ? std::optional(host::ModulatedValue{ kind, device, number }) : std::nullopt;
}

ModulationTarget targetMeant(const Json& args, const ThingRef& track, TaskDraft& draft)
{
    const auto none = [](const char* reason, std::string why) { return ModulationTarget{ .reason = reason, .why = std::move(why) }; };
    const std::string &plugin = args["plugin"].str(), &value = args["value"].str();
    const Json &param = args["parameter"], &send = args["send"];
    ModulationTarget m{ .track = track };
    if (plugin.empty() == value.empty()) return none("bad_step", kMeans);
    if (!plugin.empty()) {
        if (!param.isInt() || param.intOr(-1) < 0 || param.intOr(-1) > UINT32_MAX) return none("bad_step", kMeans);
        if (plugin.starts_with('$')) return none("no_plugin_yet", '"' + plugin + "\" is made by this task, so its plug-ins have no id yet. Do this in a second task.");
        const PlugMeant plug = plugMeant(plugin, draft);
        if (!plug.plug) return none(plug.reason, plug.why);
        if (plug.plug->track != track) return none("other_track", "It has to be on the same track, and \"" + plug.plug->name + "\" is not.");
        if (takenOut(plug.plug->device, draft)) return none("twice", "An earlier step of this task takes this plug-in out.");
        host::ParameterPlace p;
        if (host::findParameter(plugin, (uint32_t)param.intOr(0), p) != host::Found::Yes) return none("no_such_parameter", "This plug-in has no parameter with that id.");
        if (p.readOnly) return none("shown_only", "The plug-in only shows this value, it cannot be moved.");
        m.kind = Kind::Parameter;
        m.plug = plug.plug;
        m.number = p.param;
        m.label = say(texts::kPair, plug.label, p.paramName);
        return m;
    }
    if (value == "volume") m.kind = Kind::Volume, m.label = say("Volume");
    else if (value == "pan") m.kind = Kind::Pan, m.label = say("Pan");
    else if (value == "send" && send.isInt()) {
        const int sends = track->made ? kSendsOfNew : host::sendCount(channelNow(*track));
        if (send.intOr(0) < 1 || send.intOr(0) > sends) return none("no_such_send", sends ? "The track has the sends 1 to " + std::to_string(sends) + '.' : lacks(*track, "sends"));
        m.kind = Kind::SendLevel;
        m.number = (uint32_t)send.intOr(1) - 1;
        m.label = say("Send {0}", (int)send.intOr(1));
    } else {
        return none("bad_step", kMeans);
    }
    return m;
}

bool ModulationHow::operator==(const ModulationHow& o) const { return std::fabs(depth - o.depth) < 1e-5 && bothWays == o.bothWays && on == o.on; }

std::string howMeant(const Json& args, const std::optional<ModulationHow>& before, ModulationHow& out)
{
    const Json &depth = args["depth"], &polarity = args["polarity"], &on = args["on"];
    if (!before && !depth.isNumber()) return "Say how much with \"depth\", in percent of the whole range of the value, -100 to 100.";
    out = before.value_or(ModulationHow{});
    if (depth.isNumber()) out.depth = depth.numberOr(0) / 100;
    if (!(std::fabs(out.depth) <= 1)) return "\"depth\" goes from -100 to 100 percent.";
    if (polarity.isString()) {
        if (polarity.str() != "bipolar" && polarity.str() != "unipolar") return "\"polarity\" is \"bipolar\" or \"unipolar\".";
        out.bothWays = polarity.str() == "bipolar";
    }
    if (on.isBool()) out.on = on.boolOr(true);
    return {};
}

Words howText(const ModulationHow& how)
{
    char depth[32];
    snprintf(depth, sizeof depth, "%.4g %%", how.depth * 100);
    const Words all = say(texts::kPair, Words(depth), how.bothWays ? say("Bipolar") : say("Unipolar"));
    return how.on ? all : say(texts::kPair, all, say("Off"));
}

Json valueRead(const host::ModulatedValue& value)
{
    Json one = Json::object();
    switch (value.kind) {
    case Kind::Volume: return one.set("value", "volume");
    case Kind::Pan: return one.set("value", "pan");
    case Kind::SendLevel: return one.set("value", "send").set("send", (int64_t)value.number + 1);
    case Kind::Other: return one.set("value", "other");
    case Kind::Parameter: break;
    }
    const std::string id = host::pluginId(value.device);
    one.set("plugin", id).set("parameter", (int64_t)value.number);
    if (host::ParameterPlace p; host::findPlugin(id, p) == host::Found::Yes) one.set("plugin_name", p.pluginName);
    return one;
}

Json modulationsRead(uint64_t modulator)
{
    Json all = Json::array();
    for (const host::Modulation& m : host::modulationsOf(modulator)) {
        Json one = valueRead(m.moves);
        if (host::ParameterPlace p; m.moves.kind == Kind::Parameter && host::findParameter(one["plugin"].str(), m.moves.number, p) == host::Found::Yes)
            one.set("name", p.paramName).set("set_to", host::readParameter(p).text);
        one.set("depth", std::round(m.depth * 1000) / 10).set("polarity", m.bothWays ? "bipolar" : "unipolar");
        if (!m.on) one.set("on", false);
        all.push(std::move(one));
    }
    return all;
}

} // namespace cunductor::requests
