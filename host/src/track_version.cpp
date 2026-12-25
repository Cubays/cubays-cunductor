#include "cunductor/track_version.h"

#include <algorithm>

#include "arrange_api.h"
#include "internal.h"

namespace cunductor::host {
namespace {

CuTrack handle(uint64_t track) { return (CuTrack)(uintptr_t)track; }
bool can() { return A && CU_SVC_HAS_FN(CuArrangeApi, A, versionDelete); }

} // namespace

std::vector<TrackVersion> versionsOf(uint64_t track)
{
    std::vector<CuArrVersion> list((size_t)std::max(0, can() ? A->versionList(handle(track), nullptr, 0) : 0));
    if (!list.empty()) list.resize((size_t)std::clamp(A->versionList(handle(track), list.data(), (int)list.size()), 0, (int)list.size()));
    std::vector<TrackVersion> out;
    for (const CuArrVersion& v : list) out.push_back({ v.nameUtf8, v.id, v.active != 0 });
    return out;
}

Outcome newVersion(uint64_t track, bool copy, int& index)
{
    int32_t at = -1;
    if (!can()) return { false, kOlderCore };
    const Outcome o = outcome(A->versionCreate(H, handle(track), copy, &at));
    index = at;
    return o;
}

Outcome switchVersion(uint64_t track, int index) { return can() ? outcome(A->versionSwitch(H, handle(track), index)) : Outcome{ false, kOlderCore }; }
bool canNameVersions() { return A && CU_SVC_HAS_FN(CuArrangeApi, A, versionRename); }
Outcome renameVersion(uint64_t track, int index, const std::string& name) { return canNameVersions() ? outcome(A->versionRename(H, handle(track), index, name.c_str())) : Outcome{ false, kOlderCore }; }
Outcome deleteVersion(uint64_t track, int index) { return can() ? outcome(A->versionDelete(H, handle(track), index)) : Outcome{ false, kOlderCore }; }

} // namespace cunductor::host
