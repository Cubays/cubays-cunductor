// What a client listens to: Cubase renders the bars into a file, cunductor-mcp.exe reads that file.
#pragma once
#include <string>
#include "cunductor/words.h"

namespace cunductor::requests {

std::string listeningFile(const std::string& id);     // private, only for this open project
bool listeningRuns();       // Cubase stands still for it right now
// Why a task has to wait: what the host says, and such a render. Of a task's own render the host says nothing, it is the task that runs.
Words notNow();
void dropListenings();      // for the end of the mod

} // namespace cunductor::requests
