#include "part_numbers.h"

#include <algorithm>
#include <vector>

#include "came_back.h"

namespace cunductor::host {
namespace {

CameBack g_parts, g_notes;

} // namespace

CuArrPartId partNow(uint64_t part)
{
    return g_parts.standing(part, [](uint64_t n) {
        CuArrPart p{ sizeof p };
        return A && A->partInfo(n, &p) == CU_ARR_OK;
    });
}
uint64_t knownPart(CuArrPartId part) { return g_parts.first(part); }
void partIsBack(uint64_t part, CuArrPartId now) { g_parts.add(part, now); }

uint64_t knownNote(CuArrNoteId note) { return g_notes.first(note); }
void noteIsBack(uint64_t note, CuArrNoteId now) { g_notes.add(note, now); }

NotesNow::NotesNow(CuArrPartId part)
{
    const int n = A && !g_notes.empty() ? A->noteList(part, nullptr, 0) : 0;
    if (n <= 0) return;
    std::vector<CuArrNote> list((size_t)n);
    list.resize((size_t)std::clamp(A->noteList(part, list.data(), n), 0, n));
    for (const CuArrNote& c : list) there_.insert(c.id);
}
CuArrNoteId NotesNow::operator()(uint64_t note) const
{
    return g_notes.standing(note, [this](uint64_t n) { return there_.contains(n); });
}

void forgetPartNumbers()
{
    g_parts.clear();
    g_notes.clear();
}

} // namespace cunductor::host
