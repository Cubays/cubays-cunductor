// cunductor_hear: which control of a plug-in the user means. He turns it, the answer names the parameter.
#include "../target.h"
#include "read_texts.h"
#include "task_wait.h"

namespace cunductor::helper {

std::string hearText(const Json& r)
{
    const std::string &did = r["did"].str(), &why = r["why"].str();
    if (did == "waiting") return "The user has not moved a control yet, and it goes on listening. Call this tool again with \"hearing\": \"" + r["hearing"].str() + "\" alone, or with \"stop\": true to end it.";
    if (did == "shown") return "The user moved this control: \"parameter\" is good for parameter.set, automation.write, modulation.set and quick_control.point, with the id of \"plugin\". It is where they have left it; \"before\" is where it was: "
                               "parameter.set with that \"value\" as \"to_value\" brings it back, if they only wanted to show it.";
    if (did == "nobody") return "Three minutes went by and no control was moved. Ask the user, then begin anew. Some plug-ins do not tell Cubase when one is moved: then look for its name with cunductor_plugin.";
    if (did == "gone") return "The plug-in is not there any more, or the project was closed.";
    if (did == "stopped") return "It is over: nothing is listened to any more.";
    if (did == "forgotten") return "There is no such listening any more. Begin anew with \"plugin\" or \"track\".";
    return "Nothing is listened to" + (why.empty() ? std::string(".") : ": " + why + '.');
}

namespace tools {
namespace {

constexpr int kBeginMs = 10000;
constexpr DWORD kWaitMs = 45000;        // clients give up on a tool after a minute

Json schema()
{
    Json p = Json::object();
    p.set("plugin", Json::object().set("type", "string").set("description", "The plug-in (p-...) whose control the user will move: an insert, an instrument or a modulator."));
    p.set("track", Json::object().set("type", "string").set("description", "Instead of \"plugin\": any plug-in of this track (t-...)."));
    p.set("hearing", Json::object().set("type", "string").set("description", "Only when an answer said that the user has not moved one yet: its \"hearing\", instead of \"plugin\" or \"track\"."));
    p.set("stop", Json::object().set("type", "boolean").set("description", "With \"hearing\": true ends it."));
    p.set("hint", Json::object().set("type", "string").set("maxLength", 64).set("description",
        "Optional short instruction shown beside the plug-in or track in Cubase while waiting. On the first call only, in the user's language. Name the control or purpose, e.g. Turn the cutoff knob once."));
    p.set("instance", instanceProperty());
    return Json::object().set("type", "object").set("properties", std::move(p)).set("additionalProperties", false);
}

ToolResult call(const Json& arguments, const Caller& caller)
{
    Request request;
    request.op = "hear";
    if (arguments["hearing"].isNull() || arguments["stop"].boolOr(false)) {
        request.waitMs = kBeginMs;
        request.args = without(arguments, "instance");
        const Asked begun = askChosen(arguments, request, caller.cancel);
        if (!begun.instance) return begun.refusal;
        if (begun.result["over"].boolOr(true)) return { answerOf(begun, hearText(begun.result)), arguments["hearing"].isNull() };
        request.args = Json::object().set("hearing", begun.result["hearing"]);
    } else {
        request.args = Json::object().set("hearing", arguments["hearing"]);
    }
    const Asked asked = askUntilOver(arguments, request, kWaitMs, caller.cancel);
    if (!asked.instance) return asked.refusal;
    if (caller.cancel && WaitForSingleObject(caller.cancel, 0) == WAIT_OBJECT_0) {        // nobody waits for it any more
        request.args.set("stop", true);
        askChosen(arguments, request, nullptr);
    }
    const std::string& did = asked.result["did"].str();
    return { answerOf(asked, hearText(asked.result)), did != "shown" && did != "waiting" };
}

} // namespace

extern const Tool hear;
const Tool hear = {
    "cunductor_hear",
    "Cubase: let the user show a control",
    "Finds out which control of a plug-in the user means: they move it once in the plug-in's window, and the answer has the plug-in and the \"parameter\" with its id, name and value now and \"before\". For plug-ins with "
    "hundreds of parameters, or names that say nothing. Ask them to open the plug-in window. Use hint to tell them which control to move: {\"plugin\":\"p-8\"}, or {\"track\":\"t-3\"} for any plug-in of a track. "
    "It waits up to 45 seconds; when the answer says that nothing was moved yet, call it again with \"hearing\". It ends by itself after three minutes. It changes nothing and assigns no Quick Control; the one control counts that is moved first.",
    Tool::Effect::Harmless,
    schema,
    call,
};

} // namespace tools
} // namespace cunductor::helper
