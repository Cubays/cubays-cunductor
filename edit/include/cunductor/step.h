// One step of a task: what a kind of step (notes, track, volume, parameter ...) implements.
// The book calls it on its one thread only. No function of a step throws, and its destructor touches nothing in Cubase.
//
// A step links to what an earlier one creates by itself (for example a shared id the creating step fills in) and names
// that earlier step in Description::needs.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "cunductor/words.h"

namespace cunductor::edit {

// Why something did not happen.
enum class Refusal {
    None,
    UnknownId,
    NotOpen,
    NotApplied,
    Busy,
    ShutDown,
    NoRandom,
    OtherProject,
    Withdrawn,  // it was stopped before it began or between two steps: no failure
    // the task as sent
    NoSteps,
    TooManySteps,
    TooMuch,
    TextTooLong,
    BadStep,
    ChangedAfterShown,
    // a step
    StepRefused,  // the kind's own reason, in the detail
    HasChanged,   // put back: he has changed it or put something on it, the detail says what
    CannotCheck,
    NotDone,
    Needed,
    CannotPutBack,
    LeftBehind,   // an edit that failed could not be taken back; the detail says why it failed
    // the plug-in parameter step
    BadValue,
    NoChange,
    OtherTrack,
    PluginReplaced,
    ParameterChanged,
    Unreadable,
    ValueChanged,
    MeaningChanged,  // the same normalised value, but the plug-in shows something else for it than he read
    WriteAutomation,
    Modulated,
};

Words describe(Refusal refusal);

struct Value {
    Words                 text;        // as Cubase or the plug-in shows it
    std::optional<double> normalized;  // 0..1, where it has a place on a dial

    bool operator==(const Value&) const = default;
};

// For Step::onlyByUndo, of what the step has deleted.
Words undoBringsItBack();

enum class Action { Create, Change, Delete };

struct Along {
    Words       name;
    Value       old;

    bool operator==(const Along&) const = default;
};

// Everything the user is shown about a step. All of it comes from what the step will really do, never from the client's
// words about it: `count` is the number of things write() touches.
struct Description {
    Action      action = Action::Change;
    bool        replaces = false;  // overwrites or deletes something that was there
    bool        overwrites = false;  // marked as that although old and new are both said; the line then says `brief`
    Words       noun;              // what `count` counts: "track", "note", "volume"
    int32_t     count = 1;
    std::vector<Words> target;  // outermost first: track, plug-in, parameter
    Words       title;                // the step in one line; empty = made of the target
    Value       old;                  // empty where there was nothing
    Value       wanted;               // empty where there will be nothing
    std::string oldCurve, newCurve;   // of a curve, in full: JSON in the keys of the step that writes it, for the history
    Words       brief;                // `wanted` in a few words, for the step in one line; empty = take `wanted`
    std::vector<Along> along;         // what Cubase changes with it and cannot leave alone; `count` has them too
    Words       warning;              // what he should know about it
    Words       note;                 // what is good to know and no danger
    // Earlier steps (their positions in the task) this one is built on: a step that needs another cannot be fully
    // checked before the first write, and while it stays, put back leaves what it needs.
    std::vector<size_t> needs;
    bool canPutBack = true;  // false = putBack() cannot bring the old state back
    bool keeps = false;      // changes nothing in the project: nothing stays of it that put back would have to take
    bool looks = false;      // only how something looks, a colour or a name: when it does not come out, the other steps go on

    bool operator==(const Description&) const = default;
};

struct Limits {
    // From a write to the read back that proves it. 0 = write() is done and proven within its own UI turn; anything
    // else is at least 100 ms.
    int64_t settleMs = 100;
    int64_t timeLimitMs = 30000;  // from write() on; a step that has not finished by then is unknown
};

struct Check {
    enum class Verdict {
        Go,
        Later,    // in advance only, with needs: fine as far as can be seen before the earlier steps have run
        Refuse,
        Nothing,  // put back only: nothing of this step is there any more
    };
    Verdict     verdict = Verdict::Refuse;
    Refusal     refusal = Refusal::StepRefused;
    Words       detail;  // Refuse: more words. Later: what could not be checked. Go on put back: what stays, and with it what it needs.
    // Put back: what he has there in place of what write() left; empty = nothing, or nobody can tell.
    std::optional<Value> his;
    // ... and in full where `his` is too short to write it once more: JSON in the keys of a step that does. Asked when it is overwritten.
    std::function<std::string()> hisAgain;
};

struct Progress {
    enum class Status {
        Done,     // readBack() can follow
        Working,  // call resume() in a later UI turn; detail: what he reads meanwhile
        Nothing,  // ended without having changed anything
        NotNow,   // nothing was changed, he has to end something in Cubase first (detail). It is checked and tried again in a
                  // later turn, of a batch all of it. Forwards for as long as the step says so
    };
    Status      status = Status::Nothing;
    Words       detail;
};

enum class Result {
    None,            // not done
    Applied,         // read back as asked
    DifferentValue,  // there, with a value other than asked
    Partly,          // only part of it (put back: the rest is no longer as we left it)
    TakenBack,       // automation has taken it back
    NotConfirmed,    // the read back does not show it
    Unknown,         // not finished, or nobody could look
    NothingThere,    // put back found nothing to take back
};

struct Reading {
    Result               result = Result::NotConfirmed;
    std::optional<Value> reached;  // what is there now; empty = could not be read
    Words                detail;
    bool                 keeps = false;  // as Description::keeps, of a step that knew it only once it was done
};

// Steps that Cubase takes as one edit: all of them or nothing, one row in its Edit History. Everything from open() to
// close() or abort() happens in one UI turn.
class Batch {
public:
    virtual ~Batch() = default;

    virtual Check open() = 0;                           // Go; Later: it is tried again in a later turn, from the checks on; or why it cannot be
    // Go, or why nothing of it was done; LeftBehind: why it failed, and some of it may be there. row: of
    // the Edit History, 0 = there is none.
    virtual Check close(const Words& name, uint64_t& row) = 0;
    virtual bool  abort() = 0;                          // nothing of it is done; false = some of it may be there
};

class Step {
public:
    virtual ~Step() = default;

    virtual Description describe() const = 0;  // the same answer for the life of the step
    virtual Limits      limits() const { return {}; }

    // Steps that give the same batch are written together, at the place of the first of them, and put back together after all
    // that came in between. Each check() comes right before its write(), when the batch's earlier ones are written; a write()
    // or putBack() of a batch is Done, Nothing or NotNow. Nothing ends the whole batch without a change; NotNow is
    // the same, and all of it is checked and written again in a later turn; forwards only when writesAgain() of all that were written.
    virtual std::shared_ptr<Batch> batch() const { return nullptr; }
    // Its write() can be done anew after the batch has taken it back: nothing it remembers is from the time before.
    virtual bool writesAgain() const { return false; }

    // Of a batch: why putBack() cannot do it although checkPutBack() said Go, so that without Host::undoTo() it stays as it is, for
    // example a part it has deleted, or one nobody can tell whether he has worked in; "" = it can. Asked right after checkPutBack().
    virtual Words onlyByUndo() { return {}; }

    // Of a step without a batch: the row Cubase has made for it in the Edit History, 0 = none. Asked when it is written, and again
    // when it has been read back.
    virtual uint64_t row() { return 0; }
    // What of his Undo would take along with this step although no row of the Edit History is about it, in words for him ("the volume
    // of Bass"). Asked right before the Undo; only what is certain.
    virtual std::vector<Words> alsoGoes() { return {}; }
    // Cubase's Undo has taken it back, maybe with what it was in: until he does it again, there() is false.
    virtual void undone() {}
    // A moment after that (limits().settleMs), when Cubase is through with it: what its Undo leaves behind is put right here, of
    // several steps the newest first. True = something was written, whatever comes next waits as long again.
    virtual bool settled() { return false; }
    // Asked once after that: what is not as it was all the same, in words for him; "" = all is.
    virtual Words notBack() { return {}; }

    // He has undone the row a putBack() of its batch made, or done it again (`undone` false): the project has what it had before that
    // put back, or after it. Of several steps the first one first, and with Redo the last one.
    virtual void putBackUndone(bool undone) { (void)undone; }

    // For a step that was written: is it in the project now? He can undo, redo and delete in Cubase as he likes. Cheap, reads
    // only. Empty = this kind does not tell.
    virtual std::optional<bool> there() { return std::nullopt; }
    // Of one that is not there: because what it was done to is gone, say the plug-in. That took nothing back, so it does not count as
    // put back; checkPutBack() refuses and says why. Not where a later task of ours has taken that thing: its put back brings it back.
    virtual bool lost() { return false; }

    // May write() be called now? Reads only. write() follows a Go in the same UI turn with nothing in between.
    virtual Check    check() = 0;
    virtual Progress write() = 0;
    virtual std::optional<Reading> readBack() = 0;  // empty = cannot tell yet, ask again

    // Is the thing still as write() left it? Then putBack() follows in the same UI turn. Also asked about a write that
    // was never confirmed or never finished, so it looks at the project and relies on nothing else.
    // over: he has agreed that what he did to it since goes too, also where nobody can tell whether he did. Then only what cannot be
    // done at all is refused, and the putBack() after it overwrites. Reads only, so it may also be asked just to know.
    virtual Check    checkPutBack(bool over) = 0;
    virtual Progress putBack() = 0;
    virtual std::optional<Reading> readPutBack() = 0;

    // The next turn of a write() or putBack() that said Working.
    virtual Progress resume() { return { Progress::Status::Working, {} }; }
};

}  // namespace cunductor::edit
