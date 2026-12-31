// cunductor_changes: recent project edits on request.
#include "read_texts.h"
#include "../target.h"

namespace cunductor::helper::tools {
namespace {

Json schema()
{
    Json p = Json::object();
    p.set("since", Json::object().set("type", "string").set("description", "A round (\"r7\", see cunductor_history), or \"open\" for all since the project was opened. Without it: since your last round began."));
    p.set("max", Json::object().set("type", "integer").set("minimum", 1).set("maximum", 500).set("description", "How many lines, 25 without it. With more of them fewer changes are put together into one."));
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
    return { answerOf(asked, "Recent changes: first what is louder, deleted, muted or unmuted, then the rest, both the newest first. Equal changes are one line: \"count\" things, \"times\" when it was done to them more than once, \"from_bar\" to \"to_bar\" where they lie now. \"now\" is the volume of an audio event at this moment; Cubase does not keep the one before. \"not_shown\" counts what found no room: ask again with a larger \"max\". For MixConsole rows, \"during_task\" marks an editing round or the five seconds after it. Neither its presence nor its absence identifies the author. \"undone\": the change is no longer applied."), false };
}

} // namespace

extern const Tool changes;
const Tool changes = {
    "cunductor_changes",
    "Cubase: recent project edits",
    "Lists recent edits since your last round by default, with old and new values when available. MixConsole rows can include AI edits. The during_task flag indicates timing only. "
    "For \"do it as I just did\" and \"what have I changed\"; not needed otherwise. Never told, as no history has it: mute, solo, faders and outputs of MIDI tracks, expression maps, another instrument or sound, "
    "what is chosen in a plug-in's own window and is no parameter, and what was undone and then overwritten; read how it is now instead. Changes nothing.",
    Tool::Effect::Reads,
    schema,
    call,
};

} // namespace cunductor::helper::tools
