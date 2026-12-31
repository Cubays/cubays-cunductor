// cunductor_meters: where an output or a track goes over 0 dB while the user plays the song.
#include "../target.h"
#include "read_texts.h"

namespace cunductor::helper {

std::string metersText(const Json& r)
{
    const std::string& did = r["did"].str();
    if (!r["channels"].isArray()) return "Nothing to tell: " + r["why"].str() + '.';
    if (did == "watch") return "Watching. Let the user play the song, then ask with \"result\". Playing and stopping are up to them.";
    size_t over = 0;
    bool moved = false;
    for (const Json& c : r["channels"].items()) {
        over += c.has("over") || c.has("over_while_stopped");
        moved |= c.has("highest_db");
    }
    std::string s = !moved ? "Nothing was heard on what is watched." : !over ? "Nothing went over 0 dB." : std::to_string(over) + " of " + std::to_string(r["channels"].items().size()) + " watched channel(s) went over 0 dB.";
    if (r["watching"].boolOr(false)) s += " It is still watched.";
    if (r["time_over"].boolOr(false)) s += " The time of the watch is over: what was played after it was not seen.";
    return s;
}

namespace tools {
namespace {

Json schema()
{
    Json p = Json::object();
    p.set("action", Json::object().set("type", "string").set("enum", Json::array().push("watch").push("result").push("stop")).set("description",
          "\"watch\": begins, and an earlier watch is over. \"result\": what was seen so far, also while it goes on. \"stop\": ends it, with the result."));
    p.set("channels", Json::object().set("type", "array").set("items", Json::object().set("type", "string")).set("maxItems", 16).set("description",
          "With \"watch\": the tracks, groups and FX tracks by id (t-...) and the outputs by name (\"Stereo Out\"). Left out: the main output, which is enough unless the user names others."));
    p.set("minutes", Json::object().set("type", "integer").set("description", "With \"watch\": it ends by itself after so many, 1 to 60. Default 10."));
    p.set("instance", instanceProperty());
    return Json::object().set("type", "object").set("properties", std::move(p)).set("required", Json::array().push("action")).set("additionalProperties", false);
}

ToolResult call(const Json& arguments, const Caller& caller)
{
    Request request;
    request.op = "meters";
    request.args = without(arguments, "instance");
    const Asked asked = askChosen(arguments, request, caller.cancel);
    if (!asked.instance) return asked.refusal;
    return { answerOf(asked, metersText(asked.result)), !asked.result["channels"].isArray() };
}

} // namespace

extern const Tool meters;
const Tool meters = {
    "cunductor_meters",
    "Cubase: where the song goes over 0 dB",
    "Watches Cubase's own level meters while the user plays the song, and tells afterwards where it went over 0 dB: \"over\" of a channel lists the places, [bar, beat] \"from\" and \"to\", the highest level in it "
    "and how many \"times\" it went over; at most the eight longest, \"more_places\" counts the others. A place that was played twice is there once. \"highest_db\" is the highest level of all. "
    "Begin with {\"action\":\"watch\"} before the song plays, and ask with {\"action\":\"result\"} when it has played. \"channels\" says what is watched: tell the user which output it was when there are \"other_outputs\". "
    "It never plays or stops anything and works in every mode. Going over is no mistake in itself: say where, how much and how often, a few short peaks in half a sentence, and leave it to the user. "
    "\"before_the_fader\": the user has the meters at the input, so the fader is not in it. An export and cunductor_listen do not move the meters; cunductor_listen measures without playing.",
    Tool::Effect::Harmless,
    schema,
    call,
};

} // namespace tools
} // namespace cunductor::helper
