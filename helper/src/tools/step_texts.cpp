// cunductor_steps: everything about some kinds of steps. cunductor_task itself has one line of each, or it would be most of what a
// client reads before the first question.
#include "../steps/list.h"
#include "../target.h"

namespace cunductor::helper::tools {
namespace {

constexpr int kMost = 12;           // Some clients put an answer of more than 50,000 characters into a file

Json schema()
{
    Json p = Json::object();
    p.set("kinds", Json::object().set("type", "array").set("items", Json::object().set("type", "string")).set("minItems", 1).set("maxItems", kMost).set("description", "The kinds you need, 1 to 12, named as in cunductor_task: [\"track.create\", \"notes.write\"]."));
    p.set("instance", instanceProperty());         // not needed here: with several programs open a client sends it with every call
    return Json::object().set("type", "object").set("properties", std::move(p)).set("required", Json::array().push("kinds")).set("additionalProperties", false);
}

ToolResult call(const Json& arguments, const Caller&)
{
    Json kinds = Json::array();
    std::string unknown;
    for (const Json& k : arguments["kinds"].items())
        if (Json kind = steps::kindSchema(k.str()); !kind.isNull()) kinds.push(std::move(kind));
        else unknown += (unknown.empty() ? "" : ", ") + k.dump();
    if (kinds.items().empty()) return ToolResult::error("bad_argument", "There is no such kind: " + unknown + ". The description of \"kind\" in cunductor_task has them all.");
    Json out = Json::object().set("status", "ok");
    if (!unknown.empty()) out.set("message", "There is no such kind: " + unknown + ". The description of \"kind\" in cunductor_task has them all.");
    return { out.set("kinds", std::move(kinds)), false };
}

} // namespace

extern const Tool stepTexts;
const Tool stepTexts = {
    "cunductor_steps",
    "Cubase: how steps are written",
    "Gives the whole text of kinds of steps for cunductor_task: every argument with its form and limits, the rules, what the answer has, and an example. Ask before you use a kind for the first time in this conversation, for all kinds of the task in one call; what you still have before you need not be asked again. Reads nothing from Cubase and changes nothing.",
    Tool::Effect::Reads,
    schema,
    call,
};

} // namespace cunductor::helper::tools
