// A kept state in the core's form.
#pragma once
#include <cubays/service_plugins.h>

#include "cunductor/plugin_state.h"

namespace cunductor::host {

CuPluginStateView viewOf(const PluginState& state);     // good while `state` is

} // namespace cunductor::host
