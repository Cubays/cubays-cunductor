// What the mod answers to cunductor-mcp.exe.
#pragma once
#include "cunductor/messages.h"

namespace cunductor::requests {

// After host::start and before host::stop. stop() ends a running task after the step that is on its way.
void start();
void stop();

// Finds the request in the list and begins it. Every turn of its work is refused while sharing is off. UI thread.
Work answer(const Request& r);

} // namespace cunductor::requests
