// The desk: every task from the client's call to the receipt, one at a time. It joins the book (what may be written), the rounds
// (who may write now, and what belongs together), the panel (his clicks) and the client's key (the same call twice is one task).
// UI thread.
#pragma once
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/json.h"
#include "cunductor/marks.h"
#include "cunductor/panel.h"
#include "cunductor/task_book.h"
#include "round_view.h"
#include "rounds.h"
#include "task_result.h"

namespace cunductor::requests {

class PanelWindow {
public:
    virtual void set(const PanelView& v) = 0;
    virtual bool show() = 0;
    virtual bool isOpen() const = 0;                    // see Panel::isOpen
    virtual bool inSight() const = 0;                   // see Panel::inSight
    virtual bool drawn() const = 0;                     // see Panel::drawn

protected:
    ~PanelWindow() = default;
};

struct Outside {
    edit::Host& host;
    PanelWindow& panel;
    std::function<void(int ms)> callMeIn;               // Desk::tick in about ms; a later call replaces the one before
    std::function<bool()> sharing;                      // see host::sharing
    std::function<bool()> goesAhead;                    // see host::goesAhead
    std::function<void(bool on)> setGoesAhead;
    std::function<Words()> notNow;                      // see host::notNow
    std::function<Words()> undoNotNow;                  // see host::undoNotNow
    std::function<std::string()> projectName;           // of the active one
    std::function<std::string()> projectFile;           // ... see host::projectFile
    std::function<uint64_t()> visit;                    // see host::visit
    std::function<bool(uint64_t project)> comesBack;    // see host::comesBack
    std::function<bool(uint32_t process)> alive;        // whether this cunductor-mcp.exe still runs
    std::function<void(int ms)> pause;                  // while the mod stops only
    std::function<void(const std::string&)> keep;       // see host::keep
    std::function<void(const std::string&)> log;
    std::function<bool(const host::Marked&)> mark;      // see host::mark
    std::function<bool()> marksWanted;                  // see host::marksWanted
    std::function<void(const host::Marked&)> showTracks;        // see host::selectTracksOf
    std::function<std::string()> editsAt;               // see host::editsAt
    std::function<std::string()> waitsFor;              // see hearingWaitsFor
    std::function<void(bool)> editingRound = [](bool) {};
};

struct Ask {
    std::string key;                                    // the client's own name for the task
    uint64_t content = 0;                               // of everything it asked for
    Client client;
    edit::Task task;
    std::string hint;
    std::vector<Json> asked;                            // per step: what the client sent, for its history; may be empty
    std::vector<std::function<void()>> open;            // per step: opens the plug-in's window; may be empty
    std::vector<std::function<std::string()>> ids;      // per step: the id of what it has made; may be empty
    std::vector<Json> notes;                            // per step: members for the client's answer; may be null
    std::vector<std::function<Json()>> found;           // per step: members only its run finds out; may be empty
    std::vector<size_t> numbers;                        // per step: its place in what the client sent, from 0
    std::vector<Json> passed;                           // the steps that would change nothing, as the answer names them
    std::vector<std::vector<std::function<void(host::Marked&)>>> touched;   // per step: what it writes; may be empty
};

class TaskDraft;
// One step of the client's list, the `number`th from 0, into `ask`: made, or passed over because it would change nothing.
// Set = the task is not taken, and this is the answer.
std::optional<Json> addStep(Ask& ask, TaskDraft& draft, const Json& step, size_t number);
// Every step was passed over: done, and no row of it anywhere. Empty = there is something to do.
std::optional<Json> nothingToDo(const Ask& ask);

std::vector<std::string> folded(const std::vector<std::string>& titles);

// What he has agreed to beforehand or when he was told what stays: this goes back although he has changed it since.
struct Agreed {
    bool everything = false;                            // of the round
    std::vector<int64_t> changes;                       // or these, by their number in the round's history
    bool any() const { return everything || !changes.empty(); }
};

class Desk {
public:
    explicit Desk(Outside outside);

    // Empty = the key is new. Otherwise that task as it is now, or why the key cannot be used again.
    std::optional<Json> known(const std::string& key, uint64_t content);
    // Empty = a proposal would be looked at now.
    std::optional<Json> occupied();
    // Checks it, and begins it when its client may change something.
    Json propose(Ask ask);
    // By id, or by key when id is "". Empty = no such task.
    std::optional<Json> status(const std::string& id, const std::string& key);
    // A key that has not come yet is refused from now on: a stop can overtake the call it is about.
    std::optional<Json> stop(const std::string& id, const std::string& key);
    // The client has done all it wanted: {"state":"ended","round","outcome","changes","running"}, or {"state":"no_round"}.
    Json done(const Client& c, const std::string& summary, const std::string& title);
    // The rounds in the active project, newest first: {"rounds":[{"round","title","at","client","state","changes","went_with",
    // "went_too":["the volume of Bass"],"why","summary","project_closed"}],"more"}. "project_closed": from before the project was closed and
    // opened again, to be read only. "went_too" is what of his Undo has taken along, "why" is there after a
    // put back that did not begin.
    Json history();
    // One of them with its changes: {...,"ids_are_old","changes":[{"change","task","asked","target","old","wanted","state","now","why",
    // "id","id_was"}]}, and after a put back what task_result.h says. "change" is its number in the round. "asked" is the step as it was sent; its long lists only with `full`. Empty = not there.
    std::optional<Json> history(const std::string& round, bool full);
    // The project as it was before this round, for a client: backResult() of what has begun. Or notTaken; "not_on_top" with the title
    // of the "row" in the Edit History that would have to go as well, "rows" when there are more. When he has agreed to everything they
    // go, and with single changes they stay and the round goes back change by change. Empty = there is no such round.
    std::optional<Json> goBack(const Client& c, const std::string& round, Agreed agreed = {});
    // "some_stays", for everything, with those changes in "stays": nothing was done yet, he hears it before.
    // How that went: {"state":"putting_back","over":false,"round","with":["r9"],"waiting_for"}, "with" = the newer rounds that go too;
    // then "put_back", "partly_put_back", "not_put_back" with "over":true, "went_back": how many changes, "held_back": those that are
    // still in the project and "overwrote": those that took what he had set, both [{"round","change","target","old","wanted","now",..}];
    // "went_too": what of his Undo has taken along. "remarks", the same, is there for those that went back and are not quite as they were: see their "why".
    // Or notTaken, when it did not begin.
    std::optional<Json> backResult(const std::string& round);
    // Any call of this client. The mode as it is for it: "read_only", "round_allowed", "go_ahead".
    const char* heard(uint32_t process);
    const Rounds& rounds() const { return rounds_; }

    // From the panel.
    void allow();
    void stopped();
    void setMode(Mode m);
    void open(uint64_t round);
    void putBack(uint64_t round);
    void openPlugin(uint64_t change);
    void showTracks(uint64_t round);                    // selects them and scrolls to the first
    void toggleAudioCheck();
    bool takeAudioCheck();
    void clearMarks();                                  // until the next task
    void panelLost();
    void panelSeen();                                   // the tab has come on the screen
    void showPanel(bool forControl = false);             // key command or a request to move a control

    void tick();
    void projectChanged();
    void modeChanged();                                 // on the Settings page
    void marksChanged();                                // ... the switch for the frames
    void shutdown();
    void resume(const std::string& kept);               // what shutdown() of the load before kept

private:
    static constexpr size_t kTasks = 200;               // how many the book remembers, with all that putting back needs
    static constexpr int kWatchMs = 1000;               // while the panel is open or a round is on

    struct Kept {
        std::string key, id;
        uint64_t content = 0;
        uint64_t number = 0;                            // 0 = it never began
        uint64_t round = 0;
        uint64_t visit = 0;                             // the ids in it are of this one
        std::string project;                            // its name
        Cause cause = Cause::None;
        std::vector<Json> asked;
        std::vector<std::function<void()>> open;
        std::vector<std::function<std::string()>> ids;
        std::vector<Json> notes;
        std::vector<std::function<Json()>> found;
        std::vector<size_t> numbers;
        std::vector<Json> passed;
        std::vector<std::vector<std::function<void(host::Marked&)>>> touched;
        std::vector<std::string> made;                  // per step: the id its result had when the task was over
        std::optional<Json> last;                       // from before a reload: the book does not know it
    };
    // What is to begin as soon as Cubase is not in the middle of something.
    enum class Want { Nothing, Apply, PutBack };

    Kept* byId(const std::string& id);
    Kept* byName(const std::string& id, const std::string& key);
    const edit::Receipt* receiptOf(const Kept& k) const;    // NULL = the book does not know it (any more)
    void remember(Kept k);
    bool going() const { return want_ != Want::Nothing || book_.busy(); }
    bool works(uint32_t process) const;
    Json resultOf(const Kept& k);
    Json stepOf(const Kept& k, const edit::Receipt& r, Json step, size_t i) const;
    Json changesOf(const RoundState& s, bool full, bool& oldIds);
    Json notAllowed(const Client& c, const std::string& what);
    struct GoesBack {
        std::vector<std::string> tasks;                 // the newest first
        std::string inTheWay;                           // see edit::Above: then it is the tasks of this round only, unless his go too
        std::vector<std::string> his;
    };
    GoesBack goingBack(uint64_t round, bool his = false);
    Json wouldStay(uint64_t round);                     // of everything: changes no Undo reaches, [] = none
    std::vector<uint64_t> roundsOf(const std::vector<std::string>& tasks) const;
    void want(Want w, uint64_t round);
    void beginBack(uint64_t round, bool client, Agreed agreed);
    // The changes of a round, numbered from 1.
    void eachChange(uint64_t round, const std::function<void(const Kept& k, const edit::Receipt& r, size_t step, int64_t number)>& f) const;
    std::map<std::string, std::vector<size_t>> agreedSteps() const;     // of round_, for the book
    int drive();
    void start();
    bool look(const Kept& k);
    void lookAgain(bool all = false);                   // all = also the rounds he does not look at
    bool rowsChanged();                                 // Cubase's Edit History, since it was last asked

    RoundState stateOf(const Round& r) const;
    std::vector<RoundState> told() const;               // the rounds of the active project, newest first, also from before it was closed
    std::vector<RoundState> here() const;               // ... those that can still go back
    void noteFile();
    bool closedSince(uint64_t project) const;           // it was, and what is active now is the same file, opened again
    Json lineFor(const RoundState& s) const;
    Permission permission() const;
    void refresh();

    // The frames around what the last round has written: desk_marks.cpp.
    host::Marked writtenBy(uint64_t round, uint64_t after) const;       // what of it is in the project; `after` = without the tasks up to this number
    void marksFor(uint64_t round);
    void frame();
    bool framing() const;
    void bringForward();                                // for what he has to decide: the tab does if he sees it, else the window
    bool openPanel();
    bool bringBack();

    Outside out_;
    edit::TaskBook book_;
    Rounds rounds_;
    std::deque<Kept> kept_;
    std::map<uint64_t, std::string> files_;             // of each project, as it was last seen
    uint64_t numbers_ = 0;                              // the last number a task got
    Want want_ = Want::Nothing;
    int64_t wantedAt_ = 0;                              // when
    uint64_t round_ = 0;                                // of what runs or is wanted
    std::string task_;                                  // the one that runs or is wanted, not while a round goes back
    bool backwards_ = false;                            // the round goes back ...
    std::vector<uint64_t> back_;                        // ... and these with it, itself included
    bool clients_ = false;                              // a client asked for it: not when something else came on top while it waited ...
    Agreed agreed_;                                     // ... unless he has agreed to more
    Words backRefused_;                                 // why the last Put back did not begin, for round_
    std::string backReason_, backRow_;                  // ... in one word for the client; for "not_on_top" with the row in the Edit History
    Words waitingFor_;
    std::string workHint_;
    bool editing_ = false;
    int64_t graceUntil_ = 0;
    int64_t failedUntil_ = 0;
    bool waited_ = false;                               // Cubase was in the middle of something at the last turn
    std::string rowsWere_;
    uint64_t audioCheckProject_ = 0;
    uint64_t marksOf_ = 0;                              // the round whose things have frames, 0 = none, or this core has none
    uint64_t marksAfter_ = 0;                           // the last task he has cleared them after
    host::Marked marked_;                               // what has one now
    bool marksOld_ = false;                             // Cubase's Edit History has changed since
    uint64_t opened_ = 0;                               // the round he looks at, 0 = the list
    bool lost_ = false;                                 // the core has closed the panel, and it is to come back
    int triedToReopen_ = 0;
    bool closed_ = false;
};

} // namespace cunductor::requests
