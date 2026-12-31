// The kinds of steps a task can have. A new one: its own file here, one line below and one in steps.cpp, and it says what it
// touches; its schema in helper.
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <typeindex>
#include <utility>
#include <vector>

#include "cunductor/json.h"
#include "cunductor/marks.h"
#include "cunductor/song.h"
#include "cunductor/step.h"
#include "cunductor/track_names.h"
#include "thing.h"
#include "track_order.h"

namespace cunductor::requests {

// What the steps of one task share while they are made.
class TaskDraft {
public:
    // Two steps for the same thing would be checked against each other's old value. false = an earlier step has it.
    bool claim(const std::string& thing) { return claimed_.insert(thing).second; }
    bool claimed(const std::string& thing) const { return claimed_.contains(thing); }
    // A step that is passed over leaves no claim behind.
    std::set<std::string> claims() const { return claimed_; }
    void claimsAs(std::set<std::string> before) { claimed_ = std::move(before); }

    // The step at hand sets this value (see valueKey), and a later one that writes a curve over it comes after it, both ways.
    void sets(const std::string& value) { sets_[value] = step, wants(value); }
    // A later step says what the value is to be, although it may find it so already.
    void wants(const std::string& value)
    {
        if (const auto w = wanted_.find(value); w != wanted_.end()) *w->second = true;
    }
    // Turns true when a step made from now on sets or wants the value.
    std::shared_ptr<bool> wantedLater(const std::string& value)
    {
        auto& flag = wanted_[value];
        if (!flag) flag = std::make_shared<bool>(false);
        return flag;
    }
    std::optional<size_t> setBefore(const std::string& value) const
    {
        const auto s = sets_.find(value);
        return s == sets_.end() ? std::nullopt : std::optional(s->second);
    }

    // As they were at the first step that asked.
    const host::TrackNames& tracks()
    {
        if (!tracks_) tracks_ = host::readTrackNames();
        return *tracks_;
    }
    // Empty = tracks, parts and notes cannot be read here.
    const std::optional<host::Song>& song()
    {
        if (!song_) song_ = host::readSong();
        return *song_;
    }
    host::Bars bars{ std::make_shared<bool>(false) };
    // The step at hand makes these the time signatures: for the ones after it bars count by them.
    void counts(std::vector<host::Signature> signatures);

    std::shared_ptr<SongEdit> edit()
    {
        if (!edit_) edit_ = std::make_shared<SongEdit>(song() ? song()->id : 0);
        return edit_;
    }

    // The step at hand writes this: a track itself, a part or an audio event. For the frames in the project window.
    void touches(const ThingRef& thing);
    void touchesPlugin(uint64_t plugin);                    // the track it is on
    void touches(std::function<void(host::Marked&)> what) { touched_[step].push_back(std::move(what)); }
    // By the step, since it was last taken.
    std::map<size_t, std::vector<std::function<void(host::Marked&)>>> touched() { return std::exchange(touched_, {}); }

    size_t step = 0;            // the one that is being made, from 0
    int tracksMade = 0;
    bool newTracks = false;     // an earlier step makes a track, of whatever kind
    size_t notes = 0;
    bool alone = false;         // an earlier step moves what is in the song, and all that was read of it is old from then
    bool commands = false;      // the steps are Cubase's own commands
    // What an earlier step deletes. Cubase counts tracks and parts apart: a part may have the number of a track.
    std::set<uint64_t> deletedTracks, deletedParts;
    std::set<uint64_t> hidden;  // parts and audio events of a version of a track that an earlier step switches away from
    const std::shared_ptr<std::vector<ThingRef>> events = std::make_shared<std::vector<ThingRef>>();     // all audio events the steps know of
    const std::shared_ptr<RowOrder> order = std::make_shared<RowOrder>();       // see track_order.h
    const std::shared_ptr<bool> rowsMoved = std::make_shared<bool>(false);      // see Thing

    // The same track or part is the same thing for every step. Empty = nobody has asked for it yet: to be filled in.
    ThingRef& existing(Thing::Kind kind, uint64_t handle) { return existing_[{ kind, handle }]; }
    bool call(const std::string& name, const ThingRef& thing) { return names_.emplace(name, thing).second; }
    ThingRef named(const std::string& name) const
    {
        const auto n = names_.find(name);
        return n == names_.end() ? nullptr : n->second;
    }

    // One of its kind for all steps of the task, empty at first.
    template <class T>
    std::shared_ptr<T> shared()
    {
        std::shared_ptr<void>& one = shared_[typeid(T)];
        if (!one) one = std::make_shared<T>();
        return std::static_pointer_cast<T>(one);
    }

private:
    std::map<size_t, std::vector<std::function<void(host::Marked&)>>> touched_;
    std::map<std::type_index, std::shared_ptr<void>> shared_;
    std::map<std::string, std::shared_ptr<bool>> wanted_;
    std::set<std::string> claimed_;
    std::map<std::string, size_t> sets_;
    std::optional<std::optional<host::Song>> song_;
    std::shared_ptr<SongEdit> edit_;
    std::map<std::pair<Thing::Kind, uint64_t>, ThingRef> existing_;
    std::map<std::string, ThingRef> names_;
    std::optional<host::TrackNames> tracks_;
};

// Why a value that a curve holds is not set: `why`, and what works where an earlier step of the task writes that curve.
inline std::string heldBy(const TaskDraft& draft, const std::string& value, std::string why)
{
    if (draft.claimed("automation " + value)) why += " An earlier step of this task writes that curve: set the value in a second task.";
    return why;
}

struct MadeStep {
    std::unique_ptr<edit::Step> step;
    std::function<void()> open;             // shows the thing in Cubase; may be empty
    std::function<std::string()> id;        // of what it has made, for the client's next call; may be empty
    // Without a step:
    std::string reason, why;
    Json choices;                           // what it could have been: [[0.5, "-6 dB"], ...] of a parameter, [[id, name, ...], ...] else
    // With one:
    Json notes;                             // an object: what the client should know and he does not see
    std::function<Json()> found;            // what only the step's run finds out, merged into its result; may be empty
    std::vector<MadeStep> rest;             // the further changes that one element of "steps" stands for, right after it, each with a step
};
inline MadeStep noStep(const char* reason, std::string why) { return { nullptr, {}, {}, reason, std::move(why), {} }; }
// Where an earlier step writes a curve over the value, a later one that finds it "already so" is not passed over.
inline std::optional<MadeStep> curveBefore(const TaskDraft& draft, const std::string& value)
{
    if (!draft.claimed("curve " + value)) return std::nullopt;
    return noStep("twice", "An earlier step of this task writes the automation of this value: set it in a second task.");
}

constexpr char kAlone[] = "A step that inserts, removes or copies bars is alone in its task: afterwards places and ids are others. Read again, then do the rest in a second task.";

constexpr char kOnlyCommands[] = "A command of Cubase works on what is selected and open at that moment, so \"command.run\" steps are not mixed with other kinds in one task. Send the commands in a task of their own.";

// args: one element of "steps". Reads only.
MadeStep makeStep(const Json& args, TaskDraft& draft);
std::vector<std::string> stepKinds();

MadeStep trackCreate(const Json& args, TaskDraft& draft);
MadeStep partCreate(const Json& args, TaskDraft& draft);
MadeStep notesWrite(const Json& args, TaskDraft& draft);
MadeStep notesChange(const Json& args, TaskDraft& draft);
MadeStep notesDelete(const Json& args, TaskDraft& draft);
MadeStep partCopy(const Json& args, TaskDraft& draft);
MadeStep partMove(const Json& args, TaskDraft& draft);
MadeStep partRename(const Json& args, TaskDraft& draft);
MadeStep partMute(const Json& args, TaskDraft& draft);
MadeStep partDelete(const Json& args, TaskDraft& draft);
MadeStep partSplit(const Json& args, TaskDraft& draft);
MadeStep partGlue(const Json& args, TaskDraft& draft);
MadeStep trackRename(const Json& args, TaskDraft& draft);
MadeStep trackColour(const Json& args, TaskDraft& draft);
MadeStep trackMove(const Json& args, TaskDraft& draft);
MadeStep trackDelete(const Json& args, TaskDraft& draft);
MadeStep versionCreate(const Json& args, TaskDraft& draft);
MadeStep versionSwitch(const Json& args, TaskDraft& draft);
MadeStep versionRename(const Json& args, TaskDraft& draft);
MadeStep instrumentSet(const Json& args, TaskDraft& draft);
MadeStep soundSet(const Json& args, TaskDraft& draft);
MadeStep samplerSet(const Json& args, TaskDraft& draft);
MadeStep insertAdd(const Json& args, TaskDraft& draft);
MadeStep insertReplace(const Json& args, TaskDraft& draft);
MadeStep insertRemove(const Json& args, TaskDraft& draft);
MadeStep insertSwitch(const Json& args, TaskDraft& draft);
MadeStep insertBypass(const Json& args, TaskDraft& draft);
MadeStep insertMove(const Json& args, TaskDraft& draft);
MadeStep sendSet(const Json& args, TaskDraft& draft);
MadeStep outputSet(const Json& args, TaskDraft& draft);
MadeStep eqSet(const Json& args, TaskDraft& draft);
MadeStep preSet(const Json& args, TaskDraft& draft);
MadeStep stripSet(const Json& args, TaskDraft& draft);
MadeStep sideChainSet(const Json& args, TaskDraft& draft);
MadeStep modulatorAdd(const Json& args, TaskDraft& draft);
MadeStep modulatorSet(const Json& args, TaskDraft& draft);
MadeStep modulatorRemove(const Json& args, TaskDraft& draft);
MadeStep modulationSet(const Json& args, TaskDraft& draft);
MadeStep modulationRemove(const Json& args, TaskDraft& draft);
MadeStep quickControlPoint(const Json& args, TaskDraft& draft);
MadeStep quickControlClear(const Json& args, TaskDraft& draft);
MadeStep quickControlSet(const Json& args, TaskDraft& draft);
MadeStep channelCopy(const Json& args, TaskDraft& draft);
MadeStep midiOutSet(const Json& args, TaskDraft& draft);
MadeStep mixSet(const Json& args, TaskDraft& draft);
MadeStep parameterSet(const Json& args, TaskDraft& draft);
MadeStep tempoSet(const Json& args, TaskDraft& draft);
MadeStep tempoWrite(const Json& args, TaskDraft& draft);
MadeStep signatureSet(const Json& args, TaskDraft& draft);
MadeStep chordsWrite(const Json& args, TaskDraft& draft);
MadeStep markerCreate(const Json& args, TaskDraft& draft);
MadeStep markerChange(const Json& args, TaskDraft& draft);
MadeStep markerDelete(const Json& args, TaskDraft& draft);
MadeStep arrangerCreate(const Json& args, TaskDraft& draft);
MadeStep arrangerChange(const Json& args, TaskDraft& draft);
MadeStep arrangerDelete(const Json& args, TaskDraft& draft);
MadeStep audioImport(const Json& args, TaskDraft& draft);
MadeStep audioCut(const Json& args, TaskDraft& draft);
MadeStep audioMove(const Json& args, TaskDraft& draft);
MadeStep audioCopy(const Json& args, TaskDraft& draft);
MadeStep audioChange(const Json& args, TaskDraft& draft);
MadeStep audioStretch(const Json& args, TaskDraft& draft);
MadeStep audioClipSet(const Json& args, TaskDraft& draft);
MadeStep audioCurveWrite(const Json& args, TaskDraft& draft);
MadeStep audioFadeShape(const Json& args, TaskDraft& draft);
MadeStep audioProcess(const Json& args, TaskDraft& draft);
MadeStep audioUnprocess(const Json& args, TaskDraft& draft);
MadeStep audioCrossfade(const Json& args, TaskDraft& draft);
MadeStep audioDelete(const Json& args, TaskDraft& draft);
MadeStep audioGlue(const Json& args, TaskDraft& draft);
MadeStep audioKeep(const Json& args, TaskDraft& draft);
MadeStep audioRender(const Json& args, TaskDraft& draft);
MadeStep audioExport(const Json& args, TaskDraft& draft);
MadeStep controllersWrite(const Json& args, TaskDraft& draft);
MadeStep expressionWrite(const Json& args, TaskDraft& draft);
MadeStep articulationSet(const Json& args, TaskDraft& draft);
MadeStep expressionMapSet(const Json& args, TaskDraft& draft);
MadeStep automationWrite(const Json& args, TaskDraft& draft);
MadeStep automationCopy(const Json& args, TaskDraft& draft);
MadeStep automationChange(const Json& args, TaskDraft& draft);
MadeStep barsInsert(const Json& args, TaskDraft& draft);
MadeStep barsRemove(const Json& args, TaskDraft& draft);
MadeStep barsCopy(const Json& args, TaskDraft& draft);
MadeStep commandRun(const Json& args, TaskDraft& draft);

} // namespace cunductor::requests
