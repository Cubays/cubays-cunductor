#include <cubays/service_marks.h>

#include "fake_state.h"

namespace cunductor::host {
namespace {

int replace(std::vector<uint64_t>& framed, const std::vector<uint64_t>& now, int how)
{
    if (how != CU_MARKS_REPLACE) return CU_MARKS_BAD_ARG;           // Cunductor uses no other
    if (now.size() && !F->key) return CU_MARKS_NO_PROJECT;
    ++F->framings;
    framed = now;
    return (int)now.size();
}
// What is not in the project is passed over, as in the core.
int events(const CuHost*, const uint64_t* ids, int count, int how)
{
    std::vector<uint64_t> now;
    for (int i = 0; i < count; ++i)
        if (F->part(ids[i]) || F->audio(ids[i])) now.push_back(ids[i]);
    return replace(F->framedEvents, now, how);
}
int tracks(const CuHost*, const CuTrack* list, int count, int how)
{
    std::vector<uint64_t> now;
    for (int i = 0; i < count; ++i)
        if (F->track(of(list[i]))) now.push_back(of(list[i]));
    return replace(F->framedTracks, now, how);
}

} // namespace

void fakeMarks(CuMarksApi& marks)
{
    marks = { CU_MARKS_API_VERSION, sizeof marks };
    marks.events = events;
    marks.tracks = tracks;
}

} // namespace cunductor::host
