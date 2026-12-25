// Tasks of many steps: check, write, read back, receipt, put back. No Cubase, no window.
//
// One thread: no threads of its own and no locking; every call comes from the same one (in the mod, the UI thread).
//
// What the piece that connects this has to guarantee:
//  - apply() comes only for a client that may change the project, putBack() only from the user's click.
//  - After either, pump() is called in later UI turns until it returns empty.
//  - Host::activeProject() is another one while another project is active. A task waits for its own to come back; one that runs is
//    stopped, unless none is active for a moment only.
//  - While busy() is true nothing else of Cunductor writes into the project.
//  - Put back is Cubase's own Undo for what stands in its Edit History, while only rows that are to go lie on top, over all tasks of
//    the click and whatever was done to what they made; for the rest it is each step's own put back. With his rows (putBack's `his`)
//    the Undo comes first for all of them, and then only what is still there goes back by itself.
//  - shutdown() is called in CubaysModExit before the book is destroyed.
#pragma once

#include "cunductor/edit_host.h"
#include "cunductor/step.h"

#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace cunductor::edit {

// Size limits. A task above one of them is refused, never shortened. Texts are counted in bytes of UTF-8.
inline constexpr size_t  kMaxSteps = 200;     // about what can still be read through
inline constexpr int64_t kMaxCount = 20000;   // all counts together: Cubase does not answer while they are written
inline constexpr size_t  kMaxTitle = 200;     // one line of the panel
inline constexpr size_t  kMaxStepText = 500;  // each text of a step's description; Cubase's names are far shorter
inline constexpr size_t  kMaxTargetParts = 8;

inline constexpr int64_t kMinSettleMs = 100;           // a parameter needs this long before it can be believed
inline constexpr int64_t kMaxTimeLimitMs = 10 * 60 * 1000;
inline constexpr int64_t kPollMs = 50;                 // how soon to come back to a step that is still working
inline constexpr int64_t kTurnMs = 50;                 // after so much of a UI turn no further step begins in it
inline constexpr int64_t kRetryMs = 500;               // how soon to try again what was "not now"
inline constexpr int64_t kNotNowMs = 30 * 1000;        // ... and for how long when it is put back; then it stays, and he can try again
inline constexpr int64_t kPauseMs = 5000;              // for so long a running task waits while no project is active

struct Task {
    std::string title;
    uint64_t    project = 0;
    std::vector<std::unique_ptr<Step>> steps;  // run in this order
};

struct ShownStep {
    Description what;
    bool        destructive = false;    // deletes or overwrites: listed by itself, never only in a sum
    bool        checkedInPart = false;  // it could not be fully checked before the first write
    std::string unchecked;              // what that is
};

struct Tally {
    Action      action = Action::Change;
    Words       noun;
    int64_t     count = 0;
};

// What the user is shown of it. Made when the task is proposed and never changed afterwards.
struct Summary {
    std::string            title;
    std::vector<ShownStep> steps;
    std::vector<Tally>     tallies;      // per action and noun, in order of first appearance
    std::vector<size_t>    destructive;  // positions in `steps`
};

// What happened to one step in one direction.
struct Attempt {
    bool                 running = false;
    Result               result = Result::None;  // None and not running: not written
    Refusal              refusal = Refusal::None;  // why not
    Words                detail;
    Words                doing;  // while it runs: the step's words for what it is at
    std::optional<Value> reached;
    // Of a put back:
    std::optional<Value> his;       // Check::his: what stays, or with `over` what went
    std::string          hisAgain;  // Check::hisAgain of what went
    bool                 over = false;     // he had agreed to that
    bool                 ifAgreed = false; // it stays, and would go back if he agreed
    int64_t              writtenMs = 0;
    int64_t              readMs = 0;
};

struct StepRecord {
    Attempt apply;
    Attempt back;
    std::optional<bool> there;  // what look() saw after the task was over; empty = go by the attempts
    bool keeps = false;         // Description::keeps
    std::vector<Words> alsoGone;      // Step::alsoGoes of the Undo that took it back
    std::string takenBy;        // the task of ours that took it from the project after it was written; "" = none did
    bool replaced = false;      // ... and what that one did is there still: its put back brings this one back
    bool lost = false;          // `there` is false, see Step::lost
    bool placeGone = false;     // it went back, and its place then went with something older of ours: that looks as if he had done it again

    // Something of this step was written and has not been taken back, by us or by him.
    bool inPlace() const
    {
        if (keeps) return false;
        if (there) return *there || (lost && !replaced);
        return apply.result != Result::None && back.result != Result::Applied && back.result != Result::NothingThere;
    }
};

enum class State {
    Open,         // checked, not begun
    Running,      // pump() goes on
    Done,         // every step written and read back, but for one that only `looks`: that can have failed
    Stopped,      // a step failed or could not go on: `failedStep`; or Withdrawn, without one. What was done before stays
    Refused,      // `refusal` says why; nothing was written
    PuttingBack,  // pump() goes on
    PutBack,      // put back ran, whatever came of it: the records say what stays, which can be all of it
};

// Times are wall clock milliseconds, 0 = has not happened.
struct Receipt {
    std::string id;
    uint64_t    project = 0;
    Summary     shown;
    State       state = State::Open;
    Refusal     refusal = Refusal::None;  // why it was refused or stopped
    std::optional<size_t>   failedStep;
    Words                   detail;       // the kind's words to `refusal`
    std::vector<StepRecord> steps;        // one for each of shown.steps
    int64_t proposedMs = 0;
    int64_t closedMs = 0;                 // left Open
    int64_t finishedMs = 0;               // Done or Stopped
    int64_t putBackMs = 0;
    int64_t putBackDoneMs = 0;
    std::vector<std::string> undoneHis;   // titles of rows of his that the last put back has undone on the way, the newest first

    bool canPutBack() const;  // there is something a click could still take back
};

struct Proposed {
    Refusal               refusal = Refusal::None;
    std::optional<size_t> step;    // the step that was refused
    Words                 detail;
    std::string           id;      // empty when refused: nothing was recorded
};

// What lies on top of a task in the Edit History.
struct Above {
    std::vector<std::string> tasks;  // newer ones of ours that are in place, the newest first: they would have to go too
    Words inTheWay;                  // the title of his topmost row above the task. "" = he has none there
    std::vector<std::string> his;    // the titles of all of them, the newest first
};

struct Options {
    size_t capacity = 64;  // receipts kept, the oldest go first
};

class TaskBook {
public:
    explicit TaskBook(Host& host, Options options = {});
    ~TaskBook();
    TaskBook(const TaskBook&) = delete;
    TaskBook& operator=(const TaskBook&) = delete;

    // Takes the steps over and checks them. Refused with Busy while a task is open or running. A step added later is a new task.
    Proposed propose(Task task);
    void     forget(const std::string& id);   // an open task that is not to begin: as if it had never come
    Refusal  apply(const std::string& id);    // None = started
    Refusal  putBack(const std::string& id);  // None = started; may be asked again for what stayed
    // Several tasks with one click, newest first: a later one can be built on those before it. None = started; what has nothing
    // to put back is passed over. How it went stands in the receipts.
    // over: the steps of a task that go back although he has changed them since, because he has agreed; what is built on one of them
    // goes with it. For this one put back only.
    // his: Cubase's Undo goes through what he has done since.
    using Steps = std::vector<size_t>;
    Refusal  putBack(const std::vector<std::string>& ids, const std::map<std::string, Steps>& over = {}, bool his = false);
    // Of such a putBack() with all steps and his rows: what would stay, because no Undo reaches it any more. Asked before.
    struct Stays { std::string id; size_t step; Words why; };
    std::vector<Stays> wouldStay(const std::vector<std::string>& ids);

    // Before a putBack() of it and of all that came after it.
    Above    above(const std::string& id);

    // No further step. Open: closed, nothing written. Running: the step that is on its way is finished and
    // read back, no further one starts. A task that is done by then stays Done. NotOpen in every other state.
    Refusal  stop(const std::string& id);

    // Before shutdown(): the step that is on its way is finished and read back by further pump() calls, no other one starts, in
    // either direction, and no other task goes back. False = nothing runs.
    bool windUp();
    // A stop is asked for and no step is in the middle of its work: what pump() still does is read and end the run.
    bool onlyReads() const;

    // Goes on with the running task. The return is in how many milliseconds to call again, empty = nothing runs.
    std::optional<int64_t> pump();
    bool busy() const { return running_ || !back_.empty(); }
    // What he has to end in Cubase before the task goes on, in words; "" = nothing.
    Words waitingFor() const;

    // What is there of a task that is over: he may have undone, redone or deleted it in Cubase. True = it is not what it was.
    bool look(const std::string& id);

    void shutdown();  // closes what is pending without touching Cubase; later writes are refused

    std::optional<Receipt> receipt(const std::string& id) const;
    const Receipt* peek(const std::string& id) const;  // as it was last, for reading many; good until the next call

private:
    struct Entry;

    struct Objection {
        Refusal               refusal = Refusal::None;
        std::optional<size_t> step;
        Words                 detail;
    };

    Entry*    find(const std::string& id);
    void      noteThere(const Entry& next);
    void      noteTaken(const std::string& by);
    void      noteBack(const Entry& next);              // the same of a put back: what had gone back before it, and what looks done again after it
    void      notePlaces(const std::string& by);
    bool      lookAt(Entry& entry);
    bool      followBacks(Entry& entry);
    bool      isReplaced(const Entry& entry, size_t step);
    bool      madeAnew(const Entry& entry, size_t step) const;
    bool      doneAgain(const Entry& entry, size_t step);
    void      close(Entry& entry, State state, Refusal refusal);
    bool      makeId(std::string& out);
    // Every step before the first write. `shown` is filled in while a task is being proposed, null on apply.
    Objection checkAll(Entry& entry, Summary* shown);

    void drive();
    void startRun(Entry& entry, State state);
    void nextBack();
    bool pickNext(Entry& entry);
    void startApply(Entry& entry);
    void startPutBack(Entry& entry);
    bool undoRows(Entry& entry);
    void wentAlong(Entry& entry, size_t step);
    void putBackBatch(Entry& entry, std::vector<size_t> go);
    bool ifAgreed(Entry& entry, size_t step);
    void begin(Entry& entry, size_t step);
    void take(Entry& entry, const Progress& progress);
    bool read(Entry& entry);
    void judge(Entry& entry);
    void timeOut(Entry& entry);
    void stop(Entry& entry, size_t step, Refusal refusal, const Words& detail);
    void withdraw(Entry& entry);
    void finish(Entry& entry);
    void interrupt(Entry& entry, Refusal refusal);
    bool between(Entry& entry);
    bool hold(Entry& entry, const Words& why);

    Host&   host_;
    Options options_;
    std::deque<std::unique_ptr<Entry>> entries_;
    Entry*      running_ = nullptr;
    std::deque<std::string> back_;  // go back after the one that runs, in this order
    std::vector<std::pair<std::string, size_t>> undone_;    // steps Cubase's Undo has just taken back, settled() is still to come
    std::vector<std::pair<std::string, size_t>> settled_;   // ... and these are to be asked notBack()
    std::map<std::string, Steps> over_;    // ... and in them what he has agreed to
    bool his_ = false;                     // ... and that rows of his go too
    std::vector<std::pair<std::string, size_t>> wasBack_;
    std::vector<std::pair<std::string, size_t>> wasThere_;  // steps of earlier tasks that were in place when the running one began
    bool        stepping_ = false;  // inside drive(): a call from within a step must not run the task a second time
    bool        shutDown_ = false;
};

}  // namespace cunductor::edit
