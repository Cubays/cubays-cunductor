// cunductor_task_stop: the client ends its task on the way.
#include "task_texts.h"

namespace cunductor::helper::tools {
namespace {

Json schema()
{
    Json p = Json::object();
    p.set("id", Json::object().set("type", "string").set("description", "The task's id from cunductor_task. Give this or \"key\"."));
    p.set("key", Json::object().set("type", "string").set("description", "The key you gave cunductor_task."));
    p.set("instance", instanceProperty());
    return Json::object().set("type", "object").set("properties", std::move(p)).set("additionalProperties", false);
}

ToolResult call(const Json& arguments, const Caller& caller)
{
    if (arguments["id"].str().empty() && arguments["key"].str().empty()) return ToolResult::error("bad_argument", "Give \"id\" or \"key\" of the task.");
    Request request;
    request.op = "task_stop";
    request.args = without(arguments, "instance");
    const Asked asked = askChosen(arguments, request, caller.cancel);
    ToolResult out = taskAnswer(asked);
    const std::string& state = asked.result["state"].str();
    if (asked.instance && (state == "done" || state == "put_back" || state == "partly_put_back" || state == "not_put_back"))
        out.data.set("message", "There was nothing left to stop: this task was over before. " + out.data["message"].str());
    return out;
}

} // namespace

extern const Tool taskStop;
const Tool taskStop = {
    "cunductor_task_stop",
    "Cubase: stop a running task",
    "Stops a task on its way, for example because the user changed their mind in the chat. The step that is on its way is finished, no further one starts, and what is done stays. "
    "A task that is over stays as it is: the user takes a whole round back with a button in Cunductor's panel; a single thing you take back with a new task and the old value from cunductor_history.",
    Tool::Effect::Harmless,
    schema,
    call,
};

} // namespace cunductor::helper::tools
