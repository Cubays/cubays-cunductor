#pragma once
#include "cunductor/context.h"
#include "cunductor/messages.h"

namespace cunductor::requests {

// What was read, as the reply to the helper. pointing: see pointingResult.
Reply contextReply(const host::Context& c, Json pointing = {});

} // namespace cunductor::requests
