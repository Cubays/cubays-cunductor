#pragma once
#include <string>

#include "cunductor/json.h"

namespace cunductor::helper {

// The sentences that go with the end of a round and with the history. Never contain a name from the project.
std::string doneText(const Json& result);
std::string historyText(const Json& result);
std::string putBackText(const Json& result);
// `text` names the button "Allow this round": as it reads on the user's screen, where the mod has said so.
std::string withButton(std::string text, const Json& result);

} // namespace cunductor::helper
