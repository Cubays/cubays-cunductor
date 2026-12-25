// cunductor_play: playing, stopping, and the cursor, locators and cycle.
#include "../target.h"

namespace cunductor::helper {

std::string playText(const Json& r)
{
    const std::string& did = r["did"].str();
    const std::string& why = r["why"].str();
    if (did == "unavailable") return "Cubase cannot be played from here" + (why.empty() ? std::string(".") : ": " + why + '.');
    if (did == "recording") return "Cubase is recording, so nothing was done.";
    if (did == "busy") return "Cubase renders, imports or has a dialog open, so nothing was done. Try again in a moment.";
    if (did == "bad_range") return "Nothing was done: " + why + '.';
    if (did == "not_started") return "Cubase did not begin to play.";
    if (did == "not_stopped") return "Cubase did not stop.";
    if (did == "not_set") return "Cubase did not move the cursor.";
    if (did == "set") return "Set, and it stays so. \"before\" is how it was: \"set\" with its values brings that back.";
    std::string s = did == "stopped" ? "Stopped." : did == "not_playing" ? "Nothing was playing." : did == "playing" ? "Playing."
                  : did == "range" ? "Playing the bars once. Cursor, locators and cycle are given back afterwards."
                  : did == "cycle" ? "Playing the bars as a cycle. \"stop\" ends it and gives cursor, locators and cycle back."
                  : r["recording"].boolOr(false) ? "Cubase is recording." : r["playing"].boolOr(false) ? "Cubase is playing." : "Cubase is stopped.";
    if (r["was_playing"].boolOr(false)) s += " Cubase was already playing.";
    return s;
}

namespace tools {
namespace {

Json schema()
{
    Json p = Json::object();
    const auto place = [](const char* description) {
        return Json::object().set("type", "array").set("items", Json::object().set("type", "number")).set("minItems", 2).set("maxItems", 2).set("description", description);
    };
    p.set("action", Json::object().set("type", "string").set("enum", Json::array().push("play").push("stop").push("set").push("status")).set("description",
          "\"set\": moves the cursor, sets the left and right locator or switches the cycle, and all of that stays. \"status\": only tells where they are and "
          "whether Cubase plays or records."));
    p.set("from_bar", Json::object().set("type", "integer").set("description", "Only \"play\": the bar to play from. Left out: from the cursor."));
    p.set("to_bar", Json::object().set("type", "integer").set("description", "Only \"play\", with a beginning: stop after this bar."));
    p.set("from", place("Only \"play\", instead of \"from_bar\" for a beat inside a bar: [bar, beat] to play from."));
    p.set("to", place("Only \"play\", instead of \"to_bar\": [bar, beat] to stop at."));
    p.set("cycle", Json::object().set("type", "boolean").set("description", "\"play\" with an end: play the range over and over. \"set\": the cycle on or off."));
    p.set("cursor", place("Only \"set\": [bar, beat] for the cursor."));
    p.set("locators", Json::object().set("type", "array").set("items", place("[bar, beat]")).set("minItems", 2).set("maxItems", 2)
          .set("description", "Only \"set\": [left, right], each [bar, beat]."));
    p.set("instance", instanceProperty());
    return Json::object().set("type", "object").set("properties", std::move(p)).set("required", Json::array().push("action")).set("additionalProperties", false);
}

ToolResult call(const Json& arguments, const Caller& caller)
{
    Request request;
    request.op = "play";
    request.args = without(arguments, "instance");
    const Asked asked = askChosen(arguments, request, caller.cancel);
    if (!asked.instance) return asked.refusal;
    const std::string& did = asked.result["did"].str();
    const bool failed = did == "unavailable" || did == "recording" || did == "busy" || did == "bad_range" || did == "not_started" || did == "not_stopped" ||
                        did == "not_set";
    return { answerOf(asked, playText(asked.result)), failed };
}

} // namespace

extern const Tool play;
const Tool play = {
    "cunductor_play",
    "Cubase: play, stop, cursor and locators",
    "Plays and stops, sets the cursor, the locators and the cycle, and tells where they are, as [bar, beat]. It changes nothing in the project and works in every mode. "
    "To let them hear bars 9 to 16 once: {\"action\":\"play\",\"from_bar\":9,\"to_bar\":16}. To leave a cycle set over bars 17 to 24: "
    "{\"action\":\"set\",\"locators\":[[17,1],[25,1]],\"cycle\":true}. While Cubase records it does nothing. This is for the user's ears: cunductor_listen is for yours.",
    Tool::Effect::Harmless,
    schema,
    call,
};

} // namespace tools
} // namespace cunductor::helper
