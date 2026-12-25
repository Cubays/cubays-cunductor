#pragma once
#include "cunductor/messages.h"
#include "cunductor/plugin.h"
#include "cunductor/project.h"

namespace cunductor::requests {

Json trackRow(const host::ProjectTrack& t);
Json projectResult(const host::Project& p, Json tracks);        // tracks: the rows of p.tracks
Json pluginResult(const host::PluginDetails& d);

} // namespace cunductor::requests
