#pragma once
#include "../tool.h"
#include "cunductor/audio_file.h"

namespace cunductor::helper {

// What the client is told when there is no file.
std::string listenText(const Json& result);

struct Wanted {
    bool sound = false;             // the client can hear
    std::string against;            // a listening id or external WAV path, "" = none
    std::optional<Sound> earlier;   // what is in it
};
// The answer: numbers always, sound where it was asked for. `answer` is what the mod said of the file.
ToolResult listened(Json answer, const Sound& now, const Wanted& wanted);

} // namespace cunductor::helper
