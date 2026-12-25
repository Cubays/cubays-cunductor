// One request to the mod in one Cubase, over its pipe.
#pragma once
#include <windows.h>

#include "cunductor/messages.h"
#include "instances.h"

namespace cunductor::helper {

enum class Outcome {
    Answered,       // reply is set: a result or a code of the mod
    NoCunductor,    // no pipe: not installed, switched off, or just reloading
    NoAccess,       // Cubase runs as administrator or as another user
    NoAnswer,       // nothing in time: Cubase hangs
    Lost,           // the connection ended without an answer
    Closed,         // that Cubase ended
    Cancelled,
};

struct Answer {
    Outcome outcome = Outcome::NoCunductor;
    Reply reply;
};

// Returns within request.waitMs plus about a second, whatever Cubase does.
Answer ask(const Instance& instance, const Request& request, HANDLE cancel);

} // namespace cunductor::helper
