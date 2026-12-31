// cunductor_task: carries out a list of changes.
#include "../steps/list.h"
#include "step_kind.h"
#include "task_texts.h"
#include "task_wait.h"

namespace cunductor::helper::tools {
namespace {

constexpr int kTaskMs = 10000;          // long tasks are read and checked over many UI turns
constexpr int kStopMs = 3000;
constexpr int kRunMs = 20000;           // most tasks are over by then, and the answer says how it went

Json schemaWith(Json step)
{
    Json p = Json::object();
    p.set("key", Json::object().set("type", "string").set("description",
          "A name you make up for this task, new for each new task. Earlier chats used the plain ones: end it with a few random letters, for example \"softer-vocal-k7qx\". When a call brings no answer, send it again with the same key and the same content: it stays one task."));
    p.set("hint", Json::object().set("type", "string").set("maxLength", 64).set("description",
        "Optional short activity message in the user's language, shown only while this task runs. Omit for the default Working indicator. Does not change the history title."));
    p.set("title", Json::object().set("type", "string").set("description", "What the task does, in one short line the user reads in Cubase, in the user's language."));
    p.set("steps", Json::object().set("type", "array").set("description", "The changes, in the order in which they are made. 1 to 200; more go on in a second task. Leave \"title\" and \"steps\" out only when an earlier call with this key was refused as \"read_only\" and nothing in it is to change.").set("items", std::move(step)).set("minItems", 1).set("maxItems", 200));
    p.set("instance", instanceProperty());
    return Json::object().set("type", "object").set("properties", std::move(p)).set("required", Json::array().push("key")).set("additionalProperties", false);
}

Json schema() { return schemaWith(steps::stepLines()); }
Json fullSchema() { return schemaWith(steps::stepSchema()); }

ToolResult call(const Json& arguments, const Caller& caller)
{
    const std::string& key = arguments["key"].str();
    if (key.empty() || key.size() > 200) return ToolResult::error("bad_argument", "\"key\" must have 1 to 200 characters.");
    Request request;
    request.op = "task";
    request.waitMs = kTaskMs;
    request.args = without(arguments, "instance").set("client", caller.client);
    if (encode(request).size() > kMaxRequestLine) return ToolResult::error("bad_argument", "The task is too long: one call can have 64 KB. Put the rest of the notes into a second task.");
    Asked asked = askChosen(arguments, request, caller.cancel);
    if (caller.cancel && WaitForSingleObject(caller.cancel, 0) == WAIT_OBJECT_0) {
        // The client does not want it any more, and nobody hears this answer: the task must not go on.
        Request stop;
        stop.op = "task_stop";
        stop.waitMs = kStopMs;
        stop.args.set("key", key);
        askChosen(arguments, stop, nullptr);
    }
    if (!asked.instance)
        for (const char* open : { "started", "not_answering", "stopping" })
            if (asked.refusal.data["status"].str() == open)
                asked.refusal.data.set("message", "Cubase did not answer in time, so it is not known whether this task has begun. Send the same call again with the same key: "
                                                  "it is never made twice.");
    if (asked.instance && !asked.result["over"].boolOr(true)) {
        Request status;
        status.op = "task_status";
        status.args.set("key", key);
        asked = askUntilOver(arguments, status, kRunMs, caller.cancel);
    }
    return withItsKind(taskAnswer(asked), arguments, asked.result);
}

} // namespace

extern const Tool task;
const Tool task = {
    "cunductor_task",
    "Cubase: change the project",
    "Changes the open project: making, copying, moving, splitting, glueing, renaming, muting and deleting MIDI parts, writing, changing and deleting notes, cutting, glueing, trimming, moving, copying, fading, crossfading, stretching, transposing, muting and deleting audio events and their volume, making (instrument, Sampler, MIDI, audio, FX, group, VCA, folder), renaming, colouring, moving and deleting tracks, Track Versions for alternatives, loading instruments, sounds and effects, the sound and the controls of Sampler Tracks, removing, moving, switching off and bypassing effects, sends, output routing, EQ, low-cut and channel strip, side-chains, modulators (LFO, Envelope Follower ..) and what they move, copying the set-up of a channel to others, the MIDI output and channel of MIDI tracks, volume, pan, mute, solo, plug-in parameters, MIDI controllers of parts, Note Expression, articulations and expression maps, automation curves, the tempo and its changes, time signatures, chords on the Chord track, markers, arranger sections, inserting, removing and copying bars of the whole song or of some tracks, bringing in audio files, and rendering bars to a file (which changes nothing). "
    "Read first (cunductor_context, cunductor_project, cunductor_plugin, cunductor_channel, cunductor_notes, cunductor_song, cunductor_audio, cunductor_find) and use the ids and values from there. All steps are checked before the first one is written. "
    "The description of \"kind\" has one line for each kind of step. Before you use a kind for the first time in this conversation, get its arguments and rules with cunductor_steps, for all kinds you need at once: do not guess them. "
    "When \"mode\" is \"read_only\" the user allows each round themselves: call this all the same. The steps are checked, nothing is written, the answer is \"read_only\", and the panel with "
    "the button \"Allow this round\" comes up in Cubase. Then tell the user in the chat, in a sentence or two, what you want to do, ask them to press the button, and end your turn. When they say yes, call again with \"key\" alone. "
    "In the other modes do not ask first. When all you do for this message of the user is over, also after a failure, call cunductor_done. "
    "A step that makes a track, a part or an audio event can name it "
    "with \"as\", and later steps use that name: {\"kind\":\"track.create\",\"type\":\"instrument\",\"name\":\"Bass\",\"as\":\"$bass\"}, then "
    "{\"kind\":\"instrument.set\",\"track\":\"$bass\",\"instrument\":\"Vital\",\"sound\":\"s-...\"} and {\"kind\":\"part.create\",\"track\":\"$bass\",\"bar\":1,\"bars\":4,\"as\":\"$line\"}. "
    "bars.insert, bars.remove and bars.copy stand alone in their task, because places and ids are others afterwards: \"insert 4 bars and write a fill\" is one task with bars.insert, then reading again, then a second task with the notes. command.run is not mixed with other kinds either. "
    "A new instrument track is silent without instrument.set. Groove Agent SE and HALion Sonic can stay silent even with it, and their kits cannot be chosen here: Retrologue and Padshop make a sound by their parameters. In the answer, the \"target\" of a step names the track (with its number where several have that name) and the "
    "plug-in (with its slot) as the user sees them: check that they are the ones you mean. One task at a time.",
    Tool::Effect::Changes,
    schema,
    call,
    fullSchema,
    wrongForm,
};

} // namespace cunductor::helper::tools
