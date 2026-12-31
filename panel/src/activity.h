#pragma once
#include <cubays/tab_light.h>
#include "cunductor/panel.h"

namespace cunductor::panel {
inline CuTabLight activity(const PanelView& v)
{
    using P = Permission::State;
    if (v.permission.state == P::Off) return CU_LIGHT_IDLE;
    if (v.permission.state == P::Asked) return CU_LIGHT_APPROVAL;
    if (!v.waitsFor.empty()) return CU_LIGHT_WAITING;
    if (v.permission.working) return CU_LIGHT_WORKING;
    if (v.failed) return CU_LIGHT_FAILED;
    if (v.editing) return CU_LIGHT_WORKING;
    return v.graceSeconds ? CU_LIGHT_WAITING : CU_LIGHT_IDLE;
}
} // namespace cunductor::panel
