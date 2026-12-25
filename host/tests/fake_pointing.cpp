#include <cubays/service_view.h>

#include "fake_state.h"

namespace cunductor::host {
namespace {

int selectedRange(CuViewRange* out, CuTrack* tracks, int cap, int* count)
{
    if (!F->key) return CU_VIEW_NO_PROJECT;
    if (F->his.rangeFails) return CU_VIEW_UNKNOWN;
    if (F->his.range.second <= F->his.range.first) return CU_VIEW_NONE;
    out->startPpq = F->his.range.first;
    out->endPpq = F->his.range.second;
    for (int i = 0; tracks && i < cap && i < (int)F->his.rangeTracks.size(); ++i) tracks[i] = handle(F->his.rangeTracks[(size_t)i]);
    *count = (int)F->his.rangeTracks.size();
    return CU_VIEW_OK;
}

int editorRange(CuViewRange* out, CuArrPartId* parts, int cap, int* count)
{
    if (!F->key) return CU_VIEW_NO_PROJECT;
    for (int i = 0; parts && i < cap && i < (int)F->his.editedParts.size(); ++i) parts[i] = F->his.editedParts[(size_t)i];
    *count = (int)F->his.editedParts.size();
    if (F->his.editorRange.second <= F->his.editorRange.first) return CU_VIEW_NONE;
    out->startPpq = F->his.editorRange.first;
    out->endPpq = F->his.editorRange.second;
    return CU_VIEW_OK;
}

} // namespace

void fakePointing(CuViewApi& view)
{
    view.selectedRange = selectedRange;
    view.editorRange = editorRange;
}

} // namespace cunductor::host
