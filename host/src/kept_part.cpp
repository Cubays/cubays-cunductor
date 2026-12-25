#include "cunductor/kept_part.h"

#include <cmath>

#include "internal.h"
#include "part_numbers.h"

namespace cunductor::host {
namespace {

bool same(const Note& a, const Note& b)
{
    return a.pitch == b.pitch && a.velocity == b.velocity && a.channel == b.channel && std::fabs(a.start - b.start) < kSamePlace && std::fabs(a.length - b.length) < kSamePlace;
}

} // namespace

bool KeptPart::can() { return A && CU_SVC_HAS_FN(CuArrangeApi, A, partLetGo); }

std::unique_ptr<KeptPart> KeptPart::of(uint64_t part)
{
    CuArrKeptPart id = 0;
    return can() && A->partKeep(H, partNow(part), &id) == CU_ARR_OK ? std::unique_ptr<KeptPart>(new KeptPart(id, part)) : nullptr;
}

KeptPart::~KeptPart()
{
    if (A) A->partLetGo(H, id_);        // after stop() the core lets go by itself
}

Outcome KeptPart::writeAgain(uint64_t track) const
{
    CuArrPartId now = 0;
    const Outcome o = outcome(A->partRestore(H, id_, (CuTrack)(uintptr_t)track, &now));
    if (!o.ok) return o;
    partIsBack(part_, now);
    // The core does not say which note is which. Both lists have the same order, so the search begins behind the last one found.
    const std::vector<Note> again = notesOf(part_);
    std::vector<bool> taken(again.size());
    size_t next = 0;
    for (const Note& was : notes_)
        for (size_t k = 0; k < again.size(); ++k) {
            const size_t i = (next + k) % again.size();
            if (taken[i] || !same(was, again[i])) continue;
            noteIsBack(was.id, again[i].id);
            taken[i] = true;
            next = i + 1;
            break;
        }
    return o;
}

} // namespace cunductor::host
