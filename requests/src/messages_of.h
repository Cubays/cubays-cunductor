// The form in which tracks and plug-ins go to the helper, the same in every reply.
#pragma once
#include "cunductor/context_message.h"
#include "cunductor/messages.h"
#include "cunductor/project.h"

namespace cunductor::requests {

TrackMessage messageOf(const host::Track& t);
PluginMessage messageOf(const host::Plugin& p);

// NULL for Turn::Done and Turn::Again.
const char* refusalOf(host::Turn t);

} // namespace cunductor::requests
