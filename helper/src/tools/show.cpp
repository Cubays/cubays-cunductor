// cunductor_show: selecting tracks, parts and notes, and bringing them into sight.
#include "../steps/list.h"
#include "../target.h"

namespace cunductor::helper {

std::string showText(const Json& r)
{
    const std::string& did = r["did"].str();
    const std::string& why = r["why"].str();
    const std::string after = why.empty() ? std::string(".") : ": " + why + '.';
    if (did == "unavailable") return "Cubase cannot show it from here" + after;
    if (did == "busy") return "Nothing was done, the user is busy in Cubase" + after + " Try again in a moment.";
    if (did == "bad_request" || did == "gone") return "Nothing was done" + after;
    if (did == "failed") return "Cubase did not do it" + after;
    std::string s = "Done";
    if (r["notes"].isInt()) s += ": " + std::to_string(r["notes"].intOr(0)) + " note(s) selected";
    s += '.';
    if (did == "not_seen") s += " The user may not see it: the project window is minimised, or the track is hidden or in a closed folder.";
    if (did == "editor_kept") s += " The editor kept showing another part, because \"Editor Content Follows Event Selection\" is off in Cubase.";
    return s;
}

namespace tools {
namespace {

Json schema()
{
    Json p = Json::object();
    p.set("track", Json::object().set("type", "string").set("description", "A track's id (t-...): it is selected and scrolled to."));
    p.set("part", Json::object().set("type", "string").set("description", "A MIDI part's id from cunductor_notes (m-...): it is selected and scrolled to. Instead of \"track\"."));
    p.set("from_bar", Json::object().set("type", "integer").set("description", "Zooms the project window to the bars from here, as Cubase counts them."));
    p.set("to_bar", Json::object().set("type", "integer").set("description", "With \"from_bar\": the last bar shown, included."));
    Json which = Json::object();
    steps::setWhich(which);
    p.set("select_notes", Json::object().set("type", "object").set("additionalProperties", false).set("properties", without(without(which, "part"), "selected"))
          .set("description", "With \"part\": selects the notes of it that fit everything given here, {} = all of them, and opens the editor so that the user sees them."));
    p.set("editor", Json::object().set("type", "boolean").set("description", "With \"part\": opens it in the editor in the Lower Zone. Default true with \"select_notes\", else false."));
    p.set("instance", instanceProperty());
    return Json::object().set("type", "object").set("properties", std::move(p)).set("additionalProperties", false);
}

ToolResult call(const Json& arguments, const Caller& caller)
{
    Request request;
    request.op = "show";
    request.args = without(arguments, "instance");
    const Asked asked = askChosen(arguments, request, caller.cancel);
    if (!asked.instance) return asked.refusal;
    const std::string& did = asked.result["did"].str();
    const bool failed = did == "unavailable" || did == "busy" || did == "bad_request" || did == "gone" || did == "failed";
    return { answerOf(asked, showText(asked.result)), failed };
}

} // namespace

extern const Tool show;
const Tool show = {
    "cunductor_show",
    "Cubase: select and show",
    "Shows the user something in Cubase: selects a track, a MIDI part or notes, scrolls to it, zooms to bars. It changes nothing in the project, is not in the history and works in every mode; "
    "a track it selects is as one the user clicked, so record enable follows where Cubase is set to arm the selected track, except while it records. Use it when the user asks to see or to select something, not to prepare a change: the steps of cunductor_task take ids. Bars 17 to 24 of a melody: "
    "{\"track\":\"t-3\",\"from_bar\":17,\"to_bar\":24}. The high notes of a part: {\"part\":\"m-4\",\"select_notes\":{\"lowest\":72}}.",
    Tool::Effect::Harmless,
    schema,
    call,
};

} // namespace tools
} // namespace cunductor::helper
