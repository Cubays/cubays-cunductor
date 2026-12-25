// A track, a part or an audio event a step works on: one that is in the project, or one an earlier step of the same task makes.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "cunductor/automation.h"
#include "cunductor/controllers.h"
#include "cunductor/expression.h"
#include "cunductor/json.h"
#include "cunductor/song.h"
#include "cunductor/song_part.h"
#include "cunductor/step.h"

namespace cunductor::requests {

class TaskDraft;
class SongEdit;
struct Plug;
struct Audio;
struct Remake;

struct Thing;
using ThingRef = std::shared_ptr<Thing>;

struct Thing {
    enum class Kind { Track, Part, Event };
    Kind kind = Kind::Track;
    uint64_t handle = 0;            // the core's, see atHand(); 0 = not made yet
    uint64_t visit = 0;             // the host::visit() it is good for
    uint64_t channel = 0;           // of a track: what it is found again by; 0 = not known
    bool unsure = false;            // a track that is in the project, but nobody can say which one it is: nothing can be done to it
    bool made = false;              // by this task, in step number `step`, from 0
    bool copied = false;            // ... a part, as a copy of another one
    uint64_t id = 0;                // of a part that is made with a new version of its track: the one it is a copy of, by which the client knows it
    int version = 0;                // ... and the host::TrackVersion::id of that version, once it is there
    bool cut = false;               // ... and the second half of a cut: only what cuts it has to stay in this task
    std::vector<std::shared_ptr<Remake>> remakes;   // ... the steps that make another part of it, and go on with that one under this name
    const char* over = nullptr;     // why no later step can work on it: "An earlier step of this task <over>."
    bool rewritten = false;         // ... an earlier step has put notes, controllers or expression into it, or changed them
    std::vector<size_t> named;      // ... the steps that name it
    int heldBy = 0;                 // of a part: the id of the version it is in; 0 = its track had only one then
    size_t step = 0;
    std::string type;               // of a track: see host::Track
    std::string name;
    std::string was;               // its other name, when this task has renamed it: the track list knows the new one a turn later
    Words label;                    // as he and the client read it, never two alike
    int row = 0;                    // of a track, where the label says it: others have its name
    bool midi = false;              // a MIDI track: its mixer has MIDI numbers
    bool isFolder = false;          // ... a folder or an instrument stack
    std::shared_ptr<Plug> instrument;               // of a track: the one a step of this task puts on it
    bool effect = false;            // ... and this task puts effects on it
    std::optional<size_t> sampleStep;               // of a Sampler Track: the step of this task that gives it its sound
    std::optional<std::string> soundLeft;           // ... and host::samplerState as the steps of this task left it
    int soundOpened = 0;            // ... in the SongEdit::opened
    bool surround = false;          // ... made with more than two channels: its pan is not one number
    std::vector<std::weak_ptr<Thing>> inside;       // of a folder: the tracks this task puts into it
    ThingRef track;                 // of a part
    double start = 0, end = 0;      // of a part, as this task knows it
    std::map<uint64_t, double> placed;              // the notes that were in it when this task was done with it, counted from `start`
    std::set<uint64_t> ours;        // the notes this task has put into a part
    std::map<uint64_t, host::Note> left;            // ... and as it has left those it changed, counted from the start of the part
    std::map<uint64_t, host::Note> before;          // ... and as those were before this task, for when they are written anew
    std::set<uint64_t> gone;        // ... and those it has deleted
    bool wroteControllers = false;                  // of a part: this task has written some ...
    std::vector<host::Controller> controllersLeft;  // ... and this is all it has since, counted from the start of the part
    bool wroteExpression = false;                   // ... or note expression and articulations: what each note has since, and each range
    std::map<uint64_t, host::Played> playedLeft;
    std::vector<std::pair<int, std::vector<host::Held>>> heldLeft;      // by the group, counted from the start of the part
    std::map<uint64_t, host::Played> playedBefore;  // ... and how the notes it changed there were played before this task
    struct HeldRange { int group; double from, to; };
    std::vector<HeldRange> heldPlanned;             // what its steps write of it
    std::optional<std::string> mapPlanned;          // of a track: the expression map an earlier step gives it, "" = none
    std::optional<std::string> mapBefore;           // its expression map, before a step of this task gave it another one
    bool mapFromFile = false;                       // ... from a file, so nobody knows yet what is in it
    size_t mapStep = 0;                             // ... in this step
    std::vector<std::pair<host::CurveTarget, std::vector<host::CurvePoint>>> curvesLeft;    // of a track: the curves this task wrote, as it left them
    std::shared_ptr<bool> rowsMoved;               // of a track: this task has deleted or moved one, so `row` is not certain
    std::vector<std::weak_ptr<Thing>> parts;        // ... and the parts it has put on a track
    std::vector<std::weak_ptr<Thing>> events;       // ... and the audio events
    std::shared_ptr<Audio> audio;   // of an audio event, see event_thing.h: what is here of a part is not used then
    struct Range { double start, end; std::string name; std::weak_ptr<Thing> part; };
    std::vector<Range> planned;     // of a track: the parts this task will put on it

    // While the steps are made: as the part will be when the step being made has its turn.
    struct Plan {
        double start = 0, end = 0;
        bool muted = false;
        std::vector<host::Note> notes;              // from the left
        std::string name;
    };
    std::optional<Plan> plan;       // see planOf()
};

// What an argument names: an id from a reading tool, or "$name" for what an earlier step made.
struct Meant {
    ThingRef thing;
    const char* reason = "";        // without a thing
    std::string why;
};
Meant trackMeant(const std::string& ref, TaskDraft& draft);
Meant partMeant(const std::string& ref, TaskDraft& draft);

// True = `handle` is good now. After the project was away every handle is void, and the thing is looked up again: a track by its
// mixer channel, a part by its place and name where only one on its track has them. False = not made yet, not there, it is not
// certain which one it is, or it is in a version of its track that is not active: then nobody can say whether it is there still.
bool atHand(Thing& thing);
// what: "the track", "the part "Line"".
Words whyNotAtHand(const Thing& thing, const Words& what);
Words unsure(const Words& what);
Words notFoundAgain(const Words& what);
// Whether the window still says what is there. "" = it does, else what is different. A track this task makes is not looked at.
Words otherTrack(Thing& track);
Words otherPart(Thing& part);         // also its track
// Whether a step can write to it now: the first half of check(). `locked`: a locked part will do.
edit::Check notYet(const Thing& track, Words what = {});    // it has no handle: "what" cannot be looked at before it is made
edit::Check ready(Thing& thing, SongEdit& edit, bool locked = false);
// "Bass was changed since and stays", of n of them.
Words leftAlone(const Words& what, size_t n);
Thing::Plan& planOf(Thing& part);
// The same for the whole task, also while it is still to be made: for TaskDraft::claim.
inline std::string keyOf(const ThingRef& t) { return std::to_string((uintptr_t)t.get()); }
// Where in the project what was counted from Thing::start is to be counted from now: he can have moved the part, and then all in it
// went along, or pulled one of its borders, and then nothing did.
double startNow(const Thing& part, const host::Part& now);
void notePlaces(Thing& part, double start);     // after a write: what startNow() goes by, counted from `start`
Words otherBars(const std::vector<host::Bar>& read);
// The part has the controllers it had when this task was done with them.
bool controllersAsLeft(const Thing& part);
// Every curve with points on the track is one this task wrote, as it left it.
bool curvesAsLeft(const Thing& track);

// The "as" of a step that makes something. "" = done, or it has none; else why it cannot be called that.
std::string callIt(const Json& as, const ThingRef& thing, TaskDraft& draft);

// What a kind of track has, also of one that is still to be made and cannot be asked yet.
struct TrackKind {
    const char* type;               // see host::Track
    const char* word;               // "FX track"
    Words (*shown)();               // the same for him
    bool parts, signal, fader;      // takes MIDI parts; has inserts, sends and an output; has volume, mute and solo
};
const TrackKind* kindOf(const std::string& type);           // NULL = none that a task can make
// "An FX track has no MIDI output." and, where it helps, what it has instead or where to look. `what`: "sends".
std::string lacks(const Thing& track, const char* what);
std::string typeOf(const Thing& track);                     // "\"Marker\" is a track of the type \"other\"", as cunductor_project has it

// What a step answers that needs a mixer channel and got none.
std::string whyNoChannel(const Thing& track, const char* has);      // has: "volume, pan or mute"

// A name from the client, cleaned as every text from outside. "" = nothing readable is left, or it is longer than Cubase's lists show.
std::string cleanName(const Json& name);
constexpr size_t kMaxName = 100;    // characters

// The one edit all steps of a task on tracks, parts and notes are made in.
class SongEdit final : public edit::Batch {
public:
    explicit SongEdit(uint64_t song);               // host::Song::id

    Words cannot();                                 // see host::cannotEdit
    edit::Check open() override;
    edit::Check close(const Words& name, uint64_t& row) override;
    bool abort() override;
    std::optional<bool> isDone() const;             // its row stands, not undone; empty = nobody can tell
    bool leftNoRow() const { return closed_ && !row_; }     // Cubase found nothing to edit in it
    bool isNewest() const;                          // what was made in it is the newest row of the Edit History
    bool stands() const;                            // ... or lies under newer ones, and is not undone
    bool writing() const { return writing_; }       // it is open: steps of this task are written into it
    int opened() const { return opened_; }          // so often
    bool tempoWritten = false;                      // ... one for the tempo too: what lies on tracks with linear time base has moved

private:
    uint64_t song();

    uint64_t song_, visit_;
    uint64_t row_ = 0;                              // of the task, not of its put back
    uint64_t rowVisit_ = 0;                         // ... and the host::visit() its number is from
    bool writing_ = false, closed_ = false;
    int opened_ = 0, waited_ = 0;
};

// Of a write or a put back that is either done or not.
inline edit::Progress progressOf(const host::Outcome& o)
{
    using S = edit::Progress::Status;
    return { o.ok ? S::Done : o.later ? S::NotNow : S::Nothing, o.why };
}

inline edit::Check goes(Words stays = {}) { return { edit::Check::Verdict::Go, edit::Refusal::None, std::move(stays) }; }
inline edit::Check changed(Words what) { return { edit::Check::Verdict::Refuse, edit::Refusal::ChangedAfterShown, std::move(what) }; }
inline edit::Check later() { return { edit::Check::Verdict::Later, edit::Refusal::None, {} }; }
inline edit::Check nothingThere() { return { edit::Check::Verdict::Nothing, edit::Refusal::None, {} }; }
inline edit::Check refuses(Words why, edit::Refusal kind = edit::Refusal::StepRefused) { return { edit::Check::Verdict::Refuse, kind, std::move(why) }; }
// What there is now for `c`, see edit::Check::his.
inline edit::Check withHis(edit::Check c, edit::Value his, std::function<std::string()> again = {})
{
    c.his = std::move(his);
    c.hisAgain = std::move(again);
    return c;
}

// Of a put back: what he has done to the thing since, in words, all of it. He agrees to what he was told.
class Since {
public:
    void was(const Words& what) { join(his_, what); }
    void cannotTell(const Words& what) { join(unread_, what); }      // nobody knows whether he did
    void add(const edit::Check& c);                                 // of a part of it that was asked for itself
    edit::Check check(bool over, std::function<std::string()> again = {}) const;

private:
    static void join(Words& all, const Words& what);
    Words his_, unread_;
};

} // namespace cunductor::requests
