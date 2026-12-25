#include "cunductor/color.h"

#include <cubays/service_color.h>

#include "arrange_api.h"
#include "cunductor/texts.h"
#include "internal.h"

namespace cunductor::host {
namespace {

const CuColorApi* C = nullptr;      // NULL = not on this build

Color read(int slot)
{
    CuColorSlot s{ sizeof s };
    if (C->paletteGet(slot, &s) != CU_COLOR_OK) return { slot, say("colour {0}", slot + 1) };
    return { slot, s.name[0] ? Words(s.name) : say("colour {0}", slot + 1), s.argb & 0xFFFFFF };
}

} // namespace

void startColors(const CuHost* h) { C = cuGetColorApi(h); }

std::vector<Color> palette()
{
    CuColorPaletteInfo info{ sizeof info };
    std::vector<Color> all;
    if (!C || C->paletteInfo(&info) != CU_COLOR_OK || !info.projectOpen) return all;
    for (int i = 0; i < info.count; ++i) all.push_back(read(i));
    return all;
}

std::optional<TrackColor> colorOf(uint64_t track)
{
    CuColorTrackInfo i{ sizeof i };
    if (!C || !track || C->trackColorGet((CuTrack)(uintptr_t)track, &i) != CU_COLOR_OK) return std::nullopt;
    TrackColor out;
    if (i.mode == CU_COLOR_MODE_SLOT) static_cast<Color&>(out) = read(i.slot);
    else if (i.mode == CU_COLOR_MODE_DIRECT) out.mixed = true, out.name = say("a colour of its own"), out.rgb = i.directArgb & 0xFFFFFF;
    else out.name = say("default colour"), out.rgb = i.resolvedArgb & 0xFFFFFF;
    return out;
}

Outcome colorTrack(uint64_t track, int slot)
{
    if (!CU_SVC_HAS_FN(CuArrangeApi, A, trackColor)) return { false, kOlderCore };
    return outcome(A->trackColor(H, (CuTrack)(uintptr_t)track, slot));
}

} // namespace cunductor::host
