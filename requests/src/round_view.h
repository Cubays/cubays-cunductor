// What a round comes to: its entry in the panel's list, its page, and the word for its outcome in a client's answer.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "cunductor/panel.h"
#include "cunductor/task_book.h"
#include "rounds.h"
#include "task_result.h"

namespace cunductor::requests {

// One task of the round.
struct RoundTask {
    const edit::Receipt* receipt = nullptr;
    Cause cause = Cause::None;
    uint64_t number = 0;                                // for the ids of its changes
    const std::vector<std::function<void()>>* open = nullptr;   // see Ask::open
};

struct RoundState {
    const Round* round = nullptr;
    std::vector<RoundTask> tasks;                       // oldest first
    bool goesBack = false;                              // he has clicked Put back, and it is not over
    Words backRefused;                                  // why that click did not even begin
    std::vector<Words> alsoGone;                        // of his, when it was put back, here and in the rounds that went with it
    bool ended = false;                                 // its project was closed since: nothing of it can go back
    bool under = false;                                 // a later round has something in the project
};

enum class Outcome { Working, PuttingBack, Done, NotAsAsked, Stopped, Nothing, PutBack, PutBackPart, NotPutBack };
Outcome outcomeOf(const RoundState& s);
const char* codeOf(Outcome o);
std::string idOf(const Round& r);                       // "r7": its name for a client

size_t changesIn(const RoundState& s);
RoundLine lineOf(const RoundState& s, int64_t nowMs);
RoundPage pageOf(const RoundState& s, int64_t nowMs);   // without backWorks

// A change of a page: the task and the step in it.
uint64_t changeId(uint64_t task, size_t step);
uint64_t taskOf(uint64_t change);
size_t stepOf(uint64_t change);

std::string clockText(int64_t wallMs, int64_t nowMs);   // "14:32", with the day when that is another one

} // namespace cunductor::requests
