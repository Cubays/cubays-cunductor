// Cubase's own commands as a client sees them: found by words, named by an id, and which of them are not run.
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "cunductor/command.h"
#include "cunductor/json.h"

namespace cunductor::requests {

std::string commandId(const host::Command& c);                          // "Edit/Duplicate"
std::optional<host::Command> commandCalled(const std::string& id);
std::vector<host::Command> commandsWith(const std::string& words);      // every one of them, in English or in Cubase's language; the best first
std::string whyNotRun(const host::Command& c);                          // for the client; "" = it is run. A macro is refused with the first command in it that is
// How long its first row in the Edit History may take to come after Cubase has given it back, in ms: some compute first.
int firstRowMs(const host::Command& c);

// Where the focus has to be for it, as far as its name says so: "the MixConsole", "the Score Editor"; "" = it does not. For the client.
std::string placeOf(const host::Command& c);

// args {"words":"..","first":1,"max":25}: {"total","next","commands":[{"id","shown","keys","macro","now":false,"refused":".."}]}
Json commandList(const Json& args);

} // namespace cunductor::requests
