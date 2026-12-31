#include "task_texts.h"

#include <algorithm>
#include <iterator>

#include "../by_hand.h"
#include "round_texts.h"

namespace cunductor::helper {
namespace {

struct Text {
    const char* state;
    const char* reason;         // NULL = any
    const char* text;
};

// The first line that fits.
const Text kTexts[] = {
    { "running", nullptr, "It is being carried out. Ask cunductor_task_status how it ends." },
    { "done", "not_all", "It is done, but for a step that only concerns how something looks, a name or a colour: the steps that are not marked done have the reason in \"why\" or what is there in \"now\". Send those again as a new task." },
    { "done", nullptr, "Every step was written and read back from Cubase; \"now\" in a step is what is there." },
    { "stopped", "stopped_by_user", "The user stopped it on the way. The steps marked done are in the project, the others are not. Ask what they want; do not carry on by yourself." },
    { "stopped", "taken_back", "Stopped as you asked. The steps marked done are in the project, the others are not." },
    { "stopped", "project_switched", "The user switched to another project on the way. The steps marked done are in the old project." },
    { "stopped", "interrupted", "Cunductor was updated or switched off on the way. The steps marked done are in the project; \"unknown\" means nobody could look. Read the plug-ins again before you go on." },
    { "stopped", "meaning_changed", "A step was not written because the plug-in now shows another text for its value than when it was checked, most often because an earlier step switched a mode. The steps marked done are in the project, the others are not. Read the plug-in again and send the rest as a new task." },
    { "stopped", "left_behind", "A step did not come out, and Cubase could not take back what was done before it: steps marked \"unknown\" may be in the project. Tell the user to look at Cubase's Edit History. Read again before you change anything else." },
    { "stopped", nullptr, "A step did not come out, so the task ended there: see \"failed_step\" and its \"why\". The steps marked done are in the project, the others are not, also some before that one: steps on tracks, parts, notes and audio events run together, ahead of those on plug-ins and the mixer. Read again before you change anything else." },
    { "refused", "project_switched", "The user switched to another project before it began, so nothing was changed. All ids are new: read again." },
    { "refused", "taken_back", "Stopped as you asked. Nothing was changed." },
    { "refused", "stopped_by_user", "The user stopped it before anything was written. Nothing was changed. Ask what they want; do not carry on by yourself." },
    { "refused", nullptr, "Cubase had changed in the meantime, so nothing was written: see \"why\". Read again and send a new task." },
    { "putting_back", nullptr, "The user is putting it back." },
    { "put_back", "undone_in_cubase", "What the task had done is gone again: the user undid it in Cubase, or deleted what it had made. Ask what they would like instead." },
    { "partly_put_back", "undone_in_cubase", "The user undid part of it in Cubase, or deleted something it had made: the steps marked put_back are gone again, the others are still in the project. Read again before you build on it." },
    { "put_back", nullptr, "The user put it back: everything is as it was before. Ask what they would like instead." },
    { "partly_put_back", "interrupted", "Cunductor was updated or switched off while the user put it back. The steps marked put_back are back, the others are not: a step marked \"done\" or \"kept\" is still in the project, \"unknown\" means nobody could look. Read the plug-ins again before you go on." },
    { "not_put_back", "interrupted", "Cunductor was updated or switched off while the user put it back, and no step is known to be back. Read the plug-ins again before you go on." },
    { "partly_put_back", nullptr, "The user put it back, but not all of it could be: a step marked \"kept\" is still in the project, \"changed_since\" was changed by the user since and left alone, with what they have there in \"now\", \"unknown\" could not be looked at. \"why\" has the reason." },
    { "not_put_back", nullptr, "The user clicked Put back, but no step could be put back: each has the reason in \"why\". Tell the user." },

    { "not_taken", "read_only", "It is read only: the steps are fine, but nothing was changed. Tell the user in the chat, in a sentence or two, what you want to do, ask them to press \"Allow this round\" in Cunductor's panel in Cubase (the tab \"Cunductor\" of the Right Zone, or the window that has come up), and end your turn. When they say they have, call cunductor_task again with this \"key\" alone." },
    { "not_taken", "another_task", "Something is running already, and there is one task at a time: see \"why\". Wait for your own with cunductor_task_status, or try again in a moment." },
    { "not_taken", "key_used", "This key already belongs to a task with other content, perhaps from another chat. Call again with a new key." },
    { "not_taken", "taken_back", "This key was stopped before its task came, so nothing was changed. Use a new key if the change is still wanted." },
    { "not_taken", "unknown_task", "There is no task with that id or key in this Cubase. Tasks are forgotten when Cubase or Cunductor starts again." },
    { "not_taken", "forgotten", "That task is over, but so many came after it that Cunductor no longer knows how it went. Read the plug-ins to see what is there. A new task needs a new key." },
    { "not_taken", "no_project", "No project is active in this Cubase, so there is nothing to change. If the user has just opened one, ask again in a moment." },
    { "not_taken", "no_steps", "There are no \"steps\", and no refused task with this key is waiting for its round. Send the whole task." },
    { "not_taken", "no_such_value", "The plug-in does not show the value you asked for. \"choices\" lists values it does show, each with its 0 to 1 value: use one of the texts as \"to\", or a value in between as \"to_value\"." },
    { "not_taken", "no_such_parameter", "The plug-in has no parameter with that id. Take the id from cunductor_plugin." },
    { "not_taken", "value_changed", "The value changed while the task was being made. Read it again and call again with the same key." },
    { "not_taken", "no_such_command", "Cubase has no command of that id. \"choices\", if there, has some that fit, each as [id, name on the screen]; cunductor_find with \"what\":\"commands\" searches them all." },
    { "not_taken", "command_refused", "Cunductor does not run that command: see \"why\". Do it with other steps of cunductor_task or other tools of Cunductor, or ask the user to do it in Cubase." },
    { "not_taken", "command_not_now", "Cubase does not take that command as things are: see \"why\". Select what it works on with cunductor_show, or ask the user to click into the window or editor it is for, then send it again with the same key." },
    { "not_taken", "insert_off", "That insert is switched off in Cubase: see \"why\". insert.switch puts it on." },
    { "not_taken", "automation_write", "Automation Write is on for that track, or it cannot be told, so Cunductor does not change it. Ask the user to switch Write off." },
    { "not_taken", "modulated", "A modulator moves that parameter, and Cubase does not tell what it is set to. Tell the user." },
    { "not_taken", "shown_only", "The plug-in only shows that value; it cannot be set." },
    { "not_taken", "twice", "Two steps set the same thing, or one (a VCA fader, the mute of a group) moves it along: see \"why\". Keep the one you mean." },
    { "not_taken", "old_id", "That id is from before the project was switched or Cunductor was reloaded. Read again and use the new ids." },
    { "not_taken", "unknown_id", "There is no such id: see \"why\". Copy ids exactly from cunductor_context, cunductor_project, cunductor_notes or cunductor_audio. What this task makes itself goes by its \"as\" name." },
    { "not_taken", "gone", "What that id stood for is not there any more: see \"why\". Read again with cunductor_project." },
    { "not_taken", "no_plugin_yet", "A plug-in this task loads has no id yet, so its parameters cannot be set in the same task. Load it with instrument.set or insert.add, take the id from the answer, then set them in a second task." },
    { "not_taken", "no_such_plugin", "No plug-in of that name or id is installed: see \"why\". \"choices\", if there, has some that fit, each as [id, name, maker]; cunductor_find lists all." },
    { "not_taken", "no_such_destination", "The signal cannot go there: see \"why\". \"choices\", if there, has the names Cubase offers; use one of them, or the id of a group or FX track." },
    { "not_taken", "ambiguous", "More than one has that name: see \"why\". Take an id." },
    { "not_taken", "plugin_off", "The user has switched that plug-in off in Cubase's Plug-in Manager. Take another one, or tell the user." },
    { "not_taken", "no_such_sound", "There is no such sound. Copy its id exactly from cunductor_find (s-...); a preset that was moved on the disk has a new one." },
    { "not_taken", "sound_unusable", "That sound cannot be loaded: see \"why\". Take one that cunductor_find lists with \"loadable\": true, or leave the sound out: the plug-in then keeps what it has." },
    { "not_taken", "other_plugin", "That sound is for another plug-in: see \"why\". Choose one for this plug-in with \"plugin\" in cunductor_find, or load the other instrument." },
    { "not_taken", "too_many_notes", "Too many notes for one task: see \"why\". Send the first part now and the rest in a second task." },
    { "not_taken", "unknown_kind", "Cunductor has no step of that kind, and nothing was changed. The kinds it has are in \"steps\" of cunductor_task." },
    { "not_taken", "solo_active", "Something is soloed in Cubase, and then a mute does not stay. See in cunductor_project what it is, and ask the user whether it may go: mix.set with \"solo\": false takes it off, in a task before this one." },
    { "not_taken", "automation_holds", "A curve moves that value and would set it back. \"automation.change\" makes the curve as a whole higher or lower, \"automation.write\" writes it anew. Setting it directly stays only while Read is off for it." },
    { "not_taken", "other_panner", "The pan of that channel is not one number (another kind of panner, or none), so Cunductor leaves it alone: the user can set it." },
    { "not_taken", nullptr, "The task was not taken and nothing was changed: see \"why\". Correct it and call again with the same key." },
};

// Refusals for something no step of Cunductor does: the same words as in the instructions follow.
constexpr const char* kNoStep[] = { "unknown_kind", "cannot_be_set", "other_panner", "automation_write" };

} // namespace

std::string taskText(const Json& r)
{
    std::string s = "The answer is not one this version knows.";
    for (const Text& t : kTexts)
        if (r["state"].str() == t.state && (!t.reason || r["reason"].str() == t.reason)) {
            s = withButton(t.text, r);
            break;
        }
    // A task in one edit is taken back as a whole: then nothing of it is there.
    const std::vector<Json>& steps = r["steps"].items();
    constexpr char kBefore[] = "The steps marked done are in the project, the others are not, also some before that one: steps on tracks, parts, notes and audio events run together, ahead of those on plug-ins and the mixer.";
    if (const size_t at = s.find(kBefore); at != std::string::npos && !steps.empty() &&
        std::all_of(steps.begin(), steps.end(), [](const Json& step) { return step["state"].str() == "refused" || step["state"].str() == "not_started"; }))
        s.replace(at, sizeof kBefore - 1, "Nothing of the task is in the project.");
    const auto passed = [](const Json& step) { return step["state"].str() == "already_so"; };
    if (!steps.empty() && std::all_of(steps.begin(), steps.end(), passed))
        s = "Nothing was changed: it is already so, see \"why\" of each step. Tell the user.";
    else if (std::any_of(steps.begin(), steps.end(), passed))
        s += " A step marked \"already_so\" would have changed nothing and was passed over.";
    if (r["state"].str() == "not_taken" && std::any_of(std::begin(kNoStep), std::end(kNoStep), [&](const char* k) { return r["reason"].str() == k; }))
        s += std::string(" ") + kByHand;
    if (!r["waiting_for"].isNull()) s += " It waits because something is going on in Cubase, see \"waiting_for\": the user has to finish that first.";
    if (!r["belongs_to"].isNull()) s += " It belongs to the project named in \"belongs_to\", which is not the active one in Cubase now: the user has to switch back to it first.";
    for (const Json& step : r["steps"].items())
        if (step["state"].str() == "done" && step["after"].str() == "back") {
            s += " Behind the \"to\" of a \"new_curve\" with \"after\": \"back\" the value from before is there again at once. When the user will not want that (a fade-out while a sound still rings), send it again with \"after\": \"stay\"; tell them which it is.";
            break;
        }
    if (std::any_of(steps.begin(), steps.end(), [](const Json& step) { return step["state"].str() == "done" && step.has("shared_with"); }))
        s += " A part that was changed has shared copies, see \"shared_with\": the change is in those too.";
    if (r["over"].boolOr(false) && r["state"].str() != "not_taken") s += " Nothing more to do for this message of the user? Then call cunductor_done.";
    if (r["repeated"].boolOr(false)) s += " This key was sent before: this is that same task, nothing was added.";
    return s;
}

ToolResult taskAnswer(const Asked& asked)
{
    if (!asked.instance) return asked.refusal;
    const bool taken = asked.result["state"].str() != "not_taken";
    Json out = answerOf(asked, taskText(asked.result));
    if (!taken) out.set("status", "not_taken");
    return { std::move(out), !taken };
}

} // namespace cunductor::helper
