// cunductor_task_status: how a task goes on that was not over when cunductor_task answered.
#include <algorithm>

#include "task_texts.h"
#include "task_wait.h"

namespace cunductor::helper::tools {
namespace {

constexpr int kLongestWaitS = 25;       // clients give a tool call 30 to 60 seconds

Json schema()
{
    Json p = Json::object();
    p.set("id", Json::object().set("type", "string").set("description", "The task's id from cunductor_task. Give this or \"key\"."));
    p.set("key", Json::object().set("type", "string").set("description", "The key you gave cunductor_task, for when its answer did not reach you."));
    p.set("wait_s", Json::object().set("type", "integer").set("description", "Wait up to this many seconds for the task to be over, 0 to 25. Default 0: answer at once."));
    p.set("instance", instanceProperty());
    return Json::object().set("type", "object").set("properties", std::move(p)).set("additionalProperties", false);
}

ToolResult call(const Json& arguments, const Caller& caller)
{
    if (arguments["id"].str().empty() && arguments["key"].str().empty()) return ToolResult::error("bad_argument", "Give \"id\" or \"key\" of the task. cunductor_history lists what was done.");
    Request request;
    request.op = "task_status";
    request.args = without(without(arguments, "instance"), "wait_s");
    return taskAnswer(askUntilOver(arguments, request, (DWORD)std::clamp<int64_t>(arguments["wait_s"].intOr(0), 0, kLongestWaitS) * 1000, caller.cancel));
}

} // namespace

extern const Tool taskStatus;
const Tool taskStatus = {
    "cunductor_task_status",
    "Cubase: how a task stands",
    "Tells how a task from cunductor_task goes on that was not over yet, or whose answer did not reach you: what was written, and what was read back afterwards, step by step. "
    "Use \"wait_s\": 20 and call again while \"over\" is false. Say that something is done only after cunductor_task or this tool said so. Changes nothing.",
    Tool::Effect::Reads,
    schema,
    call,
};

} // namespace cunductor::helper::tools
