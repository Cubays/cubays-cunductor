// One plug-in parameter gets another value: edit::ParamStep over Cubase.
#pragma once
#include <memory>
#include <string>

#include "cunductor/parameter.h"
#include "cunductor/step.h"

namespace cunductor::requests {

// track, plugin: how he and the client read them, see names.h.
std::unique_ptr<edit::Step> parameterStep(const host::ParameterPlace& place, const Words& track, const Words& plugin, double seen, double wanted);

} // namespace cunductor::requests
