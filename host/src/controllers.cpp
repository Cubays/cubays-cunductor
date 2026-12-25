#include "cunductor/controllers.h"

#include <algorithm>

#include "cunductor/texts.h"
#include "arrange_api.h"
#include "internal.h"
#include "part_numbers.h"

namespace cunductor::host {
namespace {

Go goOf(uint32_t flags) { return flags & CU_ARR_CTL_CURVED ? Go::Curve : flags & CU_ARR_CTL_RAMP ? Go::Line : Go::Step; }

} // namespace

std::string controllersMissing()
{
    if (!A) return arrangeMissing();
    return CU_SVC_HAS_FN(CuArrangeApi, A, controllerList) && CU_SVC_HAS_FN(CuArrangeApi, A, controllersReplace) ? std::string() : kOlderCore;
}

std::vector<Controller> controllersOf(uint64_t part)
{
    if (!A || !CU_SVC_HAS_FN(CuArrangeApi, A, controllerList)) return {};
    const CuArrPartId now = partNow(part);
    const int n = A->controllerList(now, nullptr, nullptr, 0);
    if (n <= 0) return {};
    std::vector<CuArrController> list((size_t)n);
    list.resize((size_t)std::clamp(A->controllerList(now, nullptr, list.data(), n), 0, n));
    std::vector<Controller> out;
    out.reserve(list.size());
    for (const CuArrController& c : list)
        out.push_back({ { c.positionPpq, c.exact, goOf(c.flags), c.curveX, c.curveY, c.curveWeight }, (ControllerKind)c.kind, c.number, c.channel });
    return out;
}

Outcome replaceControllers(uint64_t part, ControllerKind kind, int number, int channel, double from, double to, const std::vector<Controller>& events)
{
    if (const std::string why = controllersMissing(); !why.empty()) return { false, why };
    const bool numbered = kind == ControllerKind::Cc || kind == ControllerKind::PolyPressure;
    const CuArrControllerRange range{ sizeof range, (uint32_t)kind, numbered ? number : -1, channel, from, to };
    std::vector<CuArrController> list(events.size());
    for (size_t i = 0; i < events.size(); ++i) {
        const Controller& e = events[i];
        CuArrController& c = list[i];
        c = {};
        c.positionPpq = e.point.at;
        c.exact = e.point.value;
        c.kind = (uint8_t)e.kind;
        c.number = (uint16_t)e.number;
        c.channel = (uint8_t)e.channel;
        c.flags = CU_ARR_CTL_EXACT;
        if (e.point.go == Go::Line) c.flags |= CU_ARR_CTL_RAMP;
        if (e.point.go == Go::Curve) {
            c.flags |= CU_ARR_CTL_CURVED;
            c.curveX = e.point.x;
            c.curveY = e.point.y;
            c.curveWeight = e.point.weight;
        }
    }
    const Outcome o = outcome(A->controllersReplace(H, partNow(part), &range, list.data(), (int)list.size(), nullptr));
    if (o.ok) return o;
    if (CuArrError e{ sizeof e }; CU_SVC_HAS_FN(CuArrangeApi, A, lastError) && A->lastError(H, &e) == CU_ARR_OK && e.status == CU_ARR_LOCKED)
        return { false, say("a controller there, the part or the track is locked in Cubase") };
    return o;
}

} // namespace cunductor::host
