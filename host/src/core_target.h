// A value of a track as the core names it, in the ids that hold here. In modulation.cpp.
#pragma once
#include <cubays/service_modulation.h>

#include "cunductor/modulation.h"

namespace cunductor::host {

CuModulationTarget coreTarget(const ModulatedValue& v);
ModulatedValue knownTarget(const CuModulationTarget& t);

} // namespace cunductor::host
