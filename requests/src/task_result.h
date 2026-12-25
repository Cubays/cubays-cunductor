// What a client is told about a task. The words for the user are in change_view and round_view.
#pragma once
#include <cstdint>
#include <optional>
#include <string>

#include "cunductor/json.h"
#include "cunductor/task_book.h"

namespace cunductor::requests {

// How a task ended, where the book cannot know it.
enum class Cause { None, ProjectSwitched, StoppedByUser, StoppedByClient };
// None where the book tells another end than the one `asked` for: a stop can come too late, or after a failure.
Cause causeOf(const edit::Receipt& r, Cause asked);

// {"id","title","state","over","reason","why","failed_step","can_put_back","belongs_to","steps":[{"step","target","old","wanted","state","now","why"}]}
//   state  running, done, stopped, refused, putting_back, put_back, partly_put_back, not_put_back
//   belongs_to  the name of its project, only while that is not the active one and the task can still run or be put back
//   step   not_started, running, done, other_value, partly, taken_by_automation, not_confirmed, unknown, refused
//          ... or after a put back: put_back, kept, changed_since, unknown
//          ... and then of a step that is still there: "now" what he has there, where that is known, "with_consent": it would go back
//          if he agreed; of one that took what he had set because he had agreed: "overwrote" that, "overwrote_as" the same in full, in
//          the keys of a step that writes it
Json taskResult(const edit::Receipt& r, Cause cause, const std::string& waitingFor);
const char* stateName(const edit::Receipt& r);          // the `state` of it

// A task that was not taken: {"state":"not_taken","reason","why","step"}. Nothing of it is kept.
Json notTaken(const std::string& reason, const std::string& why, std::optional<size_t> step = {});

// A step that would change nothing, passed over: {"step","state":"already_so","why"}.
Json alreadySo(size_t step, const std::string& why);
// A result of the task book with those in it, and the other steps numbered as the client sent them (`numbers`, per step).
Json withPassed(Json result, const std::vector<size_t>& numbers, const std::vector<Json>& passed);

// Done by the task, and he has undone or deleted it in Cubase since.
bool goneSince(const edit::StepRecord& s);          // done, and not in the project any more though no put back of ours took it
bool undoneByHim(const edit::StepRecord& s);        // ... and no later task of ours either

// It went back over what he had set there since: he had agreed.
bool tookHis(const edit::StepRecord& s);

// What is there of a step that was to be put back and was not.
enum class Left {
    Ours,           // our change
    Changed,        // something else by now, and it stays
    Unsure,         // nobody can tell
};
Left leftOf(const edit::StepRecord& s);
Words whyLeft(const edit::StepRecord& s);               // a sentence, never empty

const char* codeOf(edit::Refusal why);
Words sentenceOf(edit::Refusal why, const Words& detail);

} // namespace cunductor::requests
