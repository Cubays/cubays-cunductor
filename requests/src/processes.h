// Cubase's Direct Offline Processing as the client reads and writes it: {"do":"normalize","db":-1}. In the project window's own words for him.
#pragma once
#include <string>
#include <vector>

#include "cunductor/audio_process.h"
#include "cunductor/json.h"
#include "cunductor/words.h"

namespace cunductor::requests {

// "" = `out` is good, else a sentence for the client. An algorithm that Cubase does not have is left in it.
std::string processOf(const Json& given, host::SoundProcess& out);
// All that was done to an event, the first one first.
Json processList(const std::vector<host::SoundProcess>& all);

Words textOf(const host::SoundProcess& p);
Words textOf(const std::vector<host::SoundProcess>& all);           // "" = none
bool same(const host::SoundProcess& a, const host::SoundProcess& b);

} // namespace cunductor::requests
