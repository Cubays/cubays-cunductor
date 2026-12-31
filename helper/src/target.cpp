#include "target.h"

#include <thread>

#include "cunductor/context_message.h"

namespace cunductor::helper {
namespace {

constexpr int kHelloWaitMs = 1500;
constexpr int kChangingTries = 4;
constexpr DWORD kChangingPauseMs = 150;

struct Text {
    const char* status;
    const char* text;
};

const Text kTexts[] = {
    { "no_cubase", "No Cubase is running on this computer." },
    { "choose_instance", "Several Cubase programs are running. Ask the user which one is meant, then call this tool again with its id as \"instance\"." },
    { "unknown_instance", "No running Cubase has that instance id: it was closed or restarted since, or the id is wrong. \"instances\" lists what is running now." },
    { "bad_argument", "\"instance\" must be the id of a running Cubase, as text." },
    { "no_cunductor", "This Cubase does not run Cunductor: the mod is not installed there, is switched off in Settings > Mods, or is just being reloaded." },
    { "no_access", "This Cubase does not accept a connection from here. It probably runs as administrator: start Cubase normally." },
    { "not_answering", "Cubase did not answer in time. It is busy, loading or hanging. Try again in a moment." },
    { "started", "Cubase began this but did not finish in time, so it is not known what came of it. Read again before you do anything else." },
    { "closed", "That Cubase was closed before it answered." },
    { "stopping", "Cunductor was just unloaded or updated, or Cubase is closing, before it could answer. Try again in a moment." },
    { "sharing_off", "This Cubase does not share anything with AI clients, so nothing was read. Ask the user whether they want to switch it on: Settings > Mods > Cunductor > Share with AI clients." },
    { "changing", "The project, its track list, the selection or the plug-in was changing just now. Try again in a moment." },
    { "loading", "Cubase is still opening the project: its tracks are not there yet, so nothing was read or changed. With a large project this takes a minute or more. It says nothing about what is in the project: do not call it empty. Wait a few seconds and call this again." },
    { "old_id", "That id is from before the project was switched or Cunductor was reloaded, so it names nothing any more. Read again with cunductor_context or cunductor_project and use the new ids." },
    { "unknown_id", "There is no track, part, audio event or plug-in with that id. Ids come only from cunductor_context, cunductor_project, cunductor_notes and cunductor_audio: copy them exactly, never make one up." },
    { "gone", "What that id stood for is not there any more: it was removed or replaced. Read again with cunductor_context or cunductor_project." },
    { "no_parameters", "This plug-in shows Cubase no parameters, so there is nothing to read or change from outside." },
    { "other_version", "The Cunductor in this Cubase is another version than this MCP server. Restart the AI client; if that does not help, update Cunductor and restart Cubase." },
    { "cancelled", "The call was cancelled." },
    { "failed", "Cunductor could not read this from Cubase. Details are in the Cubays log." },
};

ToolResult refuse(const char* status, bool isError)
{
    return { Json::object().set("status", status).set("message", sentence(status)), isError };
}

// Asks every instance at the same time, so a hanging one costs its own wait once.
Json listInstances(const std::vector<Instance>& running, HANDLE cancel)
{
    std::vector<Answer> answers(running.size());
    std::vector<std::thread> threads;
    for (size_t i = 0; i < running.size(); ++i)
        threads.emplace_back([&, i] {
            Request hello;
            hello.op = "hello";
            hello.waitMs = kHelloWaitMs;
            answers[i] = ask(running[i], hello, cancel);
        });
    for (std::thread& t : threads) t.join();

    Json list = Json::array();
    for (size_t i = 0; i < running.size(); ++i) {
        Json j = describe(running[i]).set("status", statusOf(answers[i]));
        HelloMessage hello;
        if (answers[i].reply.ok && fromJson(answers[i].reply.result, hello) && !hello.projectName.empty())
            j.set("project_name", hello.projectName);
        list.push(std::move(j));
    }
    return list;
}

} // namespace

Json instanceProperty()
{
    return Json::object().set("type", "string").set("description",
        "Which Cubase to ask: an id from \"instances\" in an earlier answer. Leave it out when only one Cubase is running.");
}

Json describe(const Instance& i)
{
    return Json::object().set("id", i.id).set("program", i.program).set("started", i.started);
}

std::string sentence(const std::string& status)
{
    for (const Text& t : kTexts)
        if (status == t.status) return t.text;
    return sentence("failed");
}

const char* statusOf(const Answer& a)
{
    switch (a.outcome) {
    case Outcome::NoCunductor: return "no_cunductor";
    case Outcome::NoAccess: return "no_access";
    case Outcome::NoAnswer: return "not_answering";
    case Outcome::Lost: return "stopping";
    case Outcome::Closed: return "closed";
    case Outcome::Cancelled: return "cancelled";
    case Outcome::Answered: break;
    }
    if (a.reply.ok) return "ready";
    if (a.reply.code == code::busy) return "not_answering";
    if (a.reply.code == code::unknownOp) return "other_version";
    for (const char* same : { code::started, code::stopping, code::sharingOff, code::changing, code::loading, code::oldId, code::unknownId, code::gone, code::noParameters, code::otherVersion })
        if (a.reply.code == same) return same;
    return "failed";
}

Json answerOf(const Asked& asked, std::string message)
{
    Json out = Json::object().set("status", "ok").set("message", std::move(message)).set("instance", describe(*asked.instance));
    for (const Json::Member& m : asked.result.members()) out.set(m.first, m.second);
    return out;
}

Json without(const Json& arguments, std::string_view key)
{
    Json out = Json::object();
    for (const Json::Member& m : arguments.members())
        if (m.first != key) out.set(m.first, m.second);
    return out;
}

Pick pick(const std::vector<Instance>& running, const Json& wanted)
{
    if (!wanted.isNull() && !wanted.isString()) return { nullptr, "bad_argument" };
    if (running.empty()) return { nullptr, "no_cubase" };
    if (wanted.isNull() || wanted.str().empty()) {
        if (running.size() > 1) return { nullptr, "choose_instance" };
        return { &running[0] };
    }
    for (const Instance& i : running)
        if (i.id == wanted.str()) return { &i };
    return { nullptr, "unknown_instance" };
}

Asked askChosen(const Json& arguments, const Request& request, HANDLE cancel)
{
    Asked out;
    const std::vector<Instance> running = findInstances();
    Pick p = pick(running, arguments["instance"]);
    if (!p.instance) {
        const bool choose = std::string(p.status) == "choose_instance";
        out.refusal = refuse(p.status, !choose);
        if (!running.empty()) out.refusal.data.set("instances", listInstances(running, cancel));
        return out;
    }

    Answer a;
    for (int i = 0; i < kChangingTries; ++i) {
        a = ask(*p.instance, request, cancel);
        if (a.outcome != Outcome::Answered || a.reply.ok || a.reply.code != code::changing) break;
        if (WaitForSingleObject(cancel, kChangingPauseMs) == WAIT_OBJECT_0) break;
    }
    const char* status = statusOf(a);
    if (a.outcome == Outcome::Answered && a.reply.ok) {
        out.instance = *p.instance;
        if (a.reply.result["_check_audio_paths"].boolOr(false)) {
            checkAudioPaths = true;
            out.result = without(a.reply.result, "_check_audio_paths");
        } else out.result = std::move(a.reply.result);
        return out;
    }
    out.refusal = refuse(status, true);
    out.refusal.data.set("instance", describe(*p.instance));
    return out;
}

} // namespace cunductor::helper
