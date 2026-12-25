// cunductor_done: the client ends its round and says what it was.
#include "../target.h"
#include "round_texts.h"

namespace cunductor::helper {

std::string doneText(const Json& r)
{
    if (r["state"].str() != "ended") return "Nothing was changed in this round, so there is no entry for it. It is over.";
    std::string s = "The round is over. The user reads your summary in Cunductor's panel, above its changes.";
    if (r["running"].boolOr(false)) s += " A task of it is still running and goes on: say in the chat that it is not finished.";
    return s;
}

namespace tools {
namespace {

constexpr size_t kLongest = 4000;

Json schema()
{
    Json p = Json::object();
    p.set("summary", Json::object().set("type", "string").set("description",
          "For the user, in their language, one to four sentences: what is different in the project now and where, what did not work and stayed as it was, what to listen to. "
          "Only what the answers said was done. No ids; Cubase lists every change with its values below it."));
    p.set("title", Json::object().set("type", "string").set("description", "One short line for the whole round, in the user's language, when it took more than one task. Otherwise the title of the task stays."));
    p.set("instance", instanceProperty());
    return Json::object().set("type", "object").set("properties", std::move(p)).set("required", Json::array().push("summary")).set("additionalProperties", false);
}

ToolResult call(const Json& arguments, const Caller& caller)
{
    if (arguments["summary"].str().size() > kLongest || arguments["title"].str().size() > 200)
        return ToolResult::error("bad_argument", "Too long: \"summary\" has at most 4000 bytes, \"title\" 200.");
    Request request;
    request.op = "done";
    request.args = without(arguments, "instance").set("client", caller.client);
    const Asked asked = askChosen(arguments, request, caller.cancel);
    if (!asked.instance) return asked.refusal;
    return { answerOf(asked, doneText(asked.result)), false };
}

} // namespace

extern const Tool done;
const Tool done = {
    "cunductor_done",
    "Cubase: end this round",
    "Ends your round and tells the user in Cubase what it was. Call it once when all you do for one message of the user is over and you have changed something, or tried to: after the last cunductor_task, "
    "also when that failed or was stopped, and before you write your answer. What the user allowed ends with it. Not needed when you only read, nor while you wait for \"Allow this round\".",
    Tool::Effect::Harmless,
    schema,
    call,
};

} // namespace tools
} // namespace cunductor::helper
