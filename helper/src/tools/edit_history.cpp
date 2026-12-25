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
    return { answerOf(asked, "Newest first. Without \"by\" the change is the user's own. \"undone\": Redo would do it again."), false };
}

} // namespace

extern const Tool editHistory;
const Tool editHistory = {
    "cunductor_edit_history",
    "Cubase: the Edit History",
    "Lists the rows of Cubase's Edit History, titles and times only: what the user did between your rounds. What a row changed is in cunductor_changes. Changes nothing.",
    Tool::Effect::Reads,
    schema,
    call,
};

} // namespace cunductor::helper::tools
