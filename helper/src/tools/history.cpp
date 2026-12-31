// cunductor_history: what the rounds before have changed, with the old values.
#include <algorithm>

#include "../target.h"
#include "round_texts.h"

namespace cunductor::helper {

constexpr char kStays[] = " \"with_consent\": true: still in the project although the round was put back, because the user has, or may have, changed it since; \"now\" is what is there. cunductor_put_back says how it goes back all the same.";
constexpr char kOverwrote[] = " \"overwrote\" is what the user had set themselves since, before that change was put back all the same because they had agreed. To bring it back, send such a step with that value, or with the arguments in "
                              "\"overwrote_as\"; a \"sound\" there (k-...) goes into sound.set or instrument.set. Tracks, parts and what was on them come back only with Undo in Cubase's Edit History, row \"Put back: ...\".";
constexpr char kReplaced[] = " \"replaced\": a later change of an AI client overwrote or deleted it, and that one is still there.";
constexpr char kWentToo[] = " \"went_too\": what of the user's own went with this round. Tell them; Redo in Cubase's Edit History brings it back, until something else is changed.";
constexpr char kClosed[] = " \"project_closed\": true: from before the project was closed and opened again. cunductor_put_back cannot take such a round back any more, and whether its changes are in the project now depends on whether it was saved: "
                           "read before you say so. The old values are good to be sent again in a new task; the ids are not, find the tracks and parts by name.";

static bool any(const Json& list, bool (*is)(const Json&)) { return std::any_of(list.items().begin(), list.items().end(), is); }

std::string historyText(const Json& r)
{
    if (r["state"].str() == "no_round") return "There is no such round in this project. Without \"round\" you get the list.";
    // A "changes" that is a list is one round; in the list of rounds it is a number.
    if (r["changes"].isArray())
        return std::string("The changes of this round, in the order in which they were made. \"asked\" is the step as it was sent, \"old\" what was there before. To take one back, send such a step again with the "
                           "old value in a new task; what a step has made has an \"id\" and goes with a step that deletes it. \"change\" is its number for \"also\" in cunductor_put_back. Restore only changes that went back. "
                           "Read steps marked \"left_out\" with \"full\" before replaying their \"asked\" steps in a new task. If a step recreated an object, replace \"id_was\" with its new id in later steps.") +
               (r["went_too"].isArray() ? kWentToo : "") +
               (any(r["changes"], [](const Json& c) { return c["with_consent"].boolOr(false); }) ? kStays : "") +
               (any(r["changes"], [](const Json& c) { return !c["overwrote"].isNull(); }) ? kOverwrote : "") +
               (any(r["changes"], [](const Json& c) { return c["state"].str() == "replaced"; }) ? kReplaced : "") +
               (r["project_closed"].boolOr(false) ? kClosed : r["ids_are_old"].boolOr(false) ? " Another project was active since, so the ids in these steps are no longer good: find the tracks and parts again by name." : "");
    if (r["rounds"].items().empty()) return "No AI client has changed anything in this project since it was opened, and nothing is known of before that.";
    const bool told = any(r["rounds"], [](const Json& j) { return j["went_too"].isArray(); });
    return std::string("Newest first. For the changes of one, with old and new values, ask with its \"round\". \"went_with\" names the older round that included this one in its undo request. For each round, check its own state and changes before restoring anything.") + (told ? kWentToo : "") +
           (any(r["rounds"], [](const Json& j) { return j["project_closed"].boolOr(false); }) ? kClosed : "");
}

namespace tools {
namespace {

Json schema()
{
    Json p = Json::object();
    p.set("round", Json::object().set("type", "string").set("description", "A round from the list (r...): all its changes with old and new values. Without it: the list."));
    p.set("full", Json::object().set("type", "boolean").set("description", "With \"round\": also the long lists in its steps, such as notes. Only to send them again."));
    p.set("instance", instanceProperty());
    return Json::object().set("type", "object").set("properties", std::move(p)).set("additionalProperties", false);
}

ToolResult call(const Json& arguments, const Caller& caller)
{
    Request request;
    request.op = "history";
    request.args = without(arguments, "instance");
    const Asked asked = askChosen(arguments, request, caller.cancel);
    if (!asked.instance) return asked.refusal;
    return { answerOf(asked, historyText(asked.result)), asked.result["state"].str() == "no_round" };
}

} // namespace

extern const Tool history;
const Tool history = {
    "cunductor_history",
    "Cubase: what was changed before",
    "Lists what AI clients have changed in this project since Cubase started, one entry for each round, or every change of one round with its old and new value. Use it when the user wants a single thing back "
    "(\"put the bass volume back, leave the rest\"), wants later rounds again after an older one was put back, or asks what was done. For a whole round there is cunductor_put_back. Changes nothing.",
    Tool::Effect::Reads,
    schema,
    call,
};

} // namespace tools
} // namespace cunductor::helper
