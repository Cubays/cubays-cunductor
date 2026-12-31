// cunductor_put_back: the project as it was before a round.
#include <algorithm>

#include "round_texts.h"
#include "task_wait.h"

namespace cunductor::helper {

static bool any(const Json& list, bool consent)
{
    return std::any_of(list.items().begin(), list.items().end(), [&](const Json& c) { return c["with_consent"].boolOr(false) == consent; });
}

std::string withButton(std::string text, const Json& r)
{
    constexpr std::string_view kName = "Allow this round";
    const size_t at = text.find(kName);
    if (at != std::string::npos && !r["button"].str().empty()) text.replace(at, kName.size(), r["button"].str());
    return text;
}

std::string putBackText(const Json& r)
{
    const std::string& state = r["state"].str();
    if (state == "no_round") return "There is no such round in this project. cunductor_history lists them.";
    if (state == "putting_back")
        return std::string("It is not over yet, so do not tell the user that it is back. Ask cunductor_history for this round until its state is no longer \"putting_back\"; with a \"why\" there, nothing was put back.") +
               (r["waiting_for"].isNull() ? "" : " It waits because something is going on in Cubase, see \"waiting_for\": the user has to finish that first.");
    if (state == "put_back" || state == "partly_put_back" || state == "not_put_back") {
        const bool newer = !r["with"].items().empty();
        std::string s = state == "put_back" ? (newer ? "The requested round went back." : "The round is back: nothing of it is in the project any more.") :
                        state == "partly_put_back" ? "Only part of the round went back." : "Nothing of the round went back.";
        const Json& held = r["held_back"];
        if (!held.items().empty()) {
            s += " The changes in \"held_back\" are still in the project: \"old\" is the value before the round, \"wanted\" the one it wrote, \"now\" the one that is there, \"why\" the reason; one with \"partly\": true went back except for what \"now\" and \"why\" name. Name them to the user with these values.";
            if (any(held, true))
                s += " Those with \"with_consent\": true were left alone because the user has, or may have, changed them since: ask whether they are to go back all the same, and only when the user clearly says so call this again for the \"round\" of the change "
                     "with \"also\", or with \"everything\" for all of that round.";
            if (any(held, false))
                s += " The others cannot be put back now, also not with the user's consent: \"why\" says what stands in the way.";
        }
        if (!r["overwrote"].items().empty())
            s += " Those in \"overwrote\" went back over what the user had set since: tell them. \"overwrote\" there is what they had, and it stays in cunductor_history.";
        if (!r["went_too"].items().empty()) s += " \"went_too\" was the user's own and went with it: tell them. Redo in Cubase's Edit History brings it back, until something else is changed.";
        if (!r["remarks"].items().empty()) s += " Those in \"remarks\" went back, but not all is as it was: tell the user what each \"why\" says.";
        if (newer) s += " The rounds in \"with\" were newer. Check each in cunductor_history and restore only the changes that went back and the user still wants.";
        return s;
    }
    if (r["reason"].str() == "read_only")
        return withButton("It is read only, so nothing was put back. Tell the user what would go, ask them to press \"Allow this round\" in Cunductor's panel in Cubase, then call this again.", r);
    if (r["reason"].str() == "not_on_top")
        return "Nothing was put back: \"row\" (all of them in \"rows\", when there are more) lies above this round in Cubase's Edit History and is the user's own, so Cubase's Undo takes it too. Tell the user which ones and ask. When they clearly want the "
               "round gone all the same, call this again with \"everything\": they go with it.";
    if (r["reason"].str() == "some_stays")
        return "Nothing was put back yet: the changes in \"stays\" would stay, see \"why\". Tell the user before anything goes. When they want the rest back all the same, take the rounds back from the newest on, each with \"also\" and the \"change\" numbers of its others.";
    if (r["reason"].str() == "project_closed")
        return "Nothing was put back: the project was closed and opened again since this round, so there is no Undo for it any more. cunductor_history still has the old values: send a new task with those the user wants back.";
    if (r["reason"].str() == "no_such_change") return "Nothing was put back: \"also\" has the \"change\" numbers of this round from cunductor_history, see \"why\".";
    if (r["reason"].str() == "not_now") return "Nothing was put back: something was going on in Cubase for too long, see \"why\". Ask the user to finish it, then call this again as before.";
    return "Nothing was put back. \"why\" says why.";
}

namespace tools {
namespace {

constexpr DWORD kRunMs = 35000;         // longer than Cubase waits for a dialog to be closed

Json schema()
{
    Json p = Json::object();
    p.set("round", Json::object().set("type", "string").set("description", "The round from cunductor_history (r...)."));
    p.set("everything", Json::object().set("type", "boolean").set("description",
          "Only when the user has said in clear words that all of this round is to go back, also what they have changed themselves since, before (\"put everything back, my changes too\") or after an answer with \"held_back\" or \"not_on_top\". For this one call, unless they have said that you may always overwrite what they change: then give it at once."));
    p.set("also", Json::object().set("type", "array").set("items", Json::object().set("type", "integer").set("minimum", 1)).set("description",
          "The same for single changes of the round, by their \"change\" number: those the user has named. The others go back as without it."));
    p.set("instance", instanceProperty());
    return Json::object().set("type", "object").set("properties", std::move(p)).set("required", Json::array().push("round")).set("additionalProperties", false);
}

ToolResult call(const Json& arguments, const Caller& caller)
{
    if (arguments["round"].str().empty()) return ToolResult::error("bad_argument", "Give the \"round\" from cunductor_history.");
    Request request;
    request.op = "put_back";
    request.args = without(arguments, "instance").set("client", caller.client);
    Asked asked = askChosen(arguments, request, caller.cancel);
    if (asked.instance && !asked.result["over"].boolOr(true)) {
        Request status;
        status.op = "put_back_status";
        status.args.set("round", arguments["round"]);
        asked = askUntilOver(arguments, status, kRunMs, caller.cancel);
        if (!asked.instance) asked.refusal.data.set("message", "It has begun to go back, but Cubase does not answer now, so it is not known how far it came. Ask cunductor_history for this round.");
    }
    if (!asked.instance) return asked.refusal;
    const std::string& state = asked.result["state"].str();
    return { answerOf(asked, putBackText(asked.result)), state == "no_round" || state == "not_taken" };
}

} // namespace

extern const Tool putBack;
const Tool putBack = {
    "cunductor_put_back",
    "Cubase: back to before a round",
    "Requests undo of a round. Cubase's Edit History covers tracks, parts, notes and curves. The request includes newer AI rounds above it. Check each round for changes that stayed. If a user edit lies above it, nothing is done and "
    "the answer names it: with \"everything\" it goes along. Mixer values, plug-ins, their settings and routing are not in that history: each gets its old value again, whatever the user has done elsewhere since. "
    "What the user has changed since in the round's own changes is left alone, and the answer lists it in \"held_back\" with the values, while the rest goes back. "
    "When the user says in clear words that this is to go back as well, in the request itself or after that answer, give \"everything\" or \"also\" and do not ask again. Words that leave it open (\"undo that\") are no such consent: "
    "call it without, say what was left with its values, and ask; not when the user has said that you may always overwrite what they change. For a single value send a new task with the old one instead.",
    Tool::Effect::Changes,
    schema,
    call,
};

} // namespace tools
} // namespace cunductor::helper
