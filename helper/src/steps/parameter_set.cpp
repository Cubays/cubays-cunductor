// parameter.set: one plug-in parameter gets another value.
#include "list.h"

namespace cunductor::helper::steps {

Json parameterSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("parameter.set").set("description", "Gives one parameter of a plug-in or instrument another value."));
    p.set("plugin", Json::object().set("type", "string").set("description", "The plug-in's id from cunductor_context or cunductor_project (p-...)."));
    p.set("parameter", Json::object().set("type", "integer").set("description", "The parameter's id from cunductor_plugin."));
    p.set("to", Json::object().set("type", "string").set("description",
          "The wanted value as the plug-in shows it, with its unit: \"-6 dB\", \"2.5 kHz\", \"Low Pass\". See \"text\" and \"scale\" in cunductor_plugin. Give this or \"to_value\"."));
    p.set("to_value", Json::object().set("type", "number").set("description",
          "Instead of \"to\", where the text is not enough: the value from 0 to 1, taken from \"scale\" in cunductor_plugin."));
    return stepObject("Sets one parameter. The same parameter only once in a task.", std::move(p), { "kind", "plugin", "parameter" });
}

} // namespace cunductor::helper::steps
