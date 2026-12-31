// cunductor_edit_history: the rows of Cubase's own Edit History.
#include "../target.h"

namespace cunductor::helper::tools {
namespace {

Json schema()
{
    Json p = Json::object();
    p.set("max", Json::object().set("type", "integer").set("minimum", 1).set("maximum", 500).set("description", "How many rows, 50 without it."));
    p.set("instance", instanceProperty());
    return Json::object().set("type", "object").set("properties", std::move(p)).set("additionalProperties", false);
}

ToolResult call(const Json& arguments, const Caller& caller)
{
    Request request;
    request.op = "edit_history";
    request.args = without(arguments, "instance");
    const Asked asked = askChosen(arguments, request, caller.cancel);
    if (!asked.instance) return asked.refusal;
    return { answerOf(asked, "Newest first. \"by\": \"cunductor\" marks known Cunductor edits. Other rows have no confirmed author. \"undone\": Redo would do it again."), false };
}

} // namespace

extern const Tool editHistory;
const Tool editHistory = {
    "cunductor_edit_history",
    "Cubase: the Edit History",
    "Lists titles and times in Cubase's Edit History, including known Cunductor edits. Use cunductor_changes for recent edit details. Changes nothing.",
    Tool::Effect::Reads,
    schema,
    call,
};

} // namespace cunductor::helper::tools
