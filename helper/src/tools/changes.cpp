// cunductor_changes: what the user has changed by hand.
#include "read_texts.h"
#include "../target.h"

namespace cunductor::helper::tools {
namespace {

Json schema()
{
    Json p = Json::object();
    p.set("since", Json::object().set("type", "string").set("description", "A round (\"r7\", see cunductor_history), or \"open\" for all since the project was opened. Without it: since your last round began, or since you last asked when changes from before that round are still untold."));
    p.set("max", Json::object().set("type", "integer").set("minimum", 1).set("maximum", 500).set("description", "How many changes, 100 without it."));
    p.set("instance", instanceProperty());
    return Json::object().set("type", "object").set("properties", std::move(p)).set("additionalProperties", false);
}

ToolResult call(const Json& arguments, const Caller& caller)
{
    Request request;
    request.op = "changes";
    request.args = without(arguments, "instance");
    request.waitMs = kLongReadMs;
    const Asked asked = askChosen(arguments, request, caller.cancel);
    if (!asked.instance) return asked.refusal;
    return { answerOf(asked, "The user's own changes, newest first; yours are not among them. \"undone\": they have taken it back, so it is not in the project."), false };
}

} // namespace

extern const Tool changes;
const Tool changes = {
    "cunductor_changes",
    "Cubase: what the user changed",
    "Tells what the user has changed in the project by hand since your last round: which value, part, track, plug-in or sound, with the old and the new value where there is one. "
    "\"user_changed\" in any answer is the number of changes you have not asked for yet. \"not_told\" says what could not be compared. Never told: what is chosen in an effect's own window and is "
    "no parameter, what was changed inside an instrument but for another preset and what a history has, and what was undone and then overwritten. "
    "Not needed when the user has said that they touch nothing, or that you may overwrite what they change. Changes nothing.",
    Tool::Effect::Reads,
    schema,
    call,
};

} // namespace cunductor::helper::tools
