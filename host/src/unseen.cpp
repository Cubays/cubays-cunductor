#include "cunductor/unseen.h"

#include <algorithm>

#include "arrange_api.h"
#include "cunductor/host.h"
#include "cunductor/song_part.h"
#include "cunductor/track_names.h"
#include "internal.h"
#include "part_numbers.h"

namespace cunductor::host {
namespace {

bool read(uint64_t part, CuArrPartContent& out)
{
    return A && CU_SVC_HAS_FN(CuArrangeApi, A, partContent) && A->partContent(partNow(part), &out) == CU_ARR_OK;
}

Answer answer(int32_t otherContent)
{
    return otherContent == 0 ? Answer::No : otherContent == 1 ? Answer::Yes : Answer::Unknown;
}

} // namespace

Answer partHoldsMore(uint64_t part)
{
    CuArrPartContent c{ sizeof c };
    if (!read(part, c)) return Answer::Unknown;
    if (c.otherContent) log(std::string("the part holds more than notes: ") + c.whatUtf8);
    return answer(c.otherContent);
}

Answer partHoldsHidden(uint64_t part)
{
    CuArrPartContent c{ sizeof c };
    c.hiddenContent = -1;           // an older core does not write it
    return read(part, c) ? answer(c.hiddenContent) : Answer::Unknown;
}

Answer trackHoldsMore(uint64_t track, std::string* first)
{
    CuArrTrackContent c{ sizeof c };
    if (!A || !CU_SVC_HAS_FN(CuArrangeApi, A, trackContent) || A->trackContent((CuTrack)(uintptr_t)track, &c) != CU_ARR_OK) return Answer::Unknown;
    if (c.otherContent) log(std::string("the track holds more: ") + c.whatUtf8);
    if (first) *first = c.whatUtf8;
    return answer(c.otherContent);
}

std::optional<uint64_t> printOfPart(uint64_t part)
{
    uint64_t print = 0;
    return A && CU_SVC_HAS_FN(CuArrangeApi, A, partPrint) && A->partPrint(partNow(part), &print) == CU_ARR_OK ? std::optional(print) : std::nullopt;
}

std::optional<uint64_t> printOfTrack(uint64_t track)
{
    uint64_t print = 0;
    return A && CU_SVC_HAS_FN(CuArrangeApi, A, trackPrint) && A->trackPrint((CuTrack)(uintptr_t)track, &print) == CU_ARR_OK ? std::optional(print) : std::nullopt;
}

std::optional<int> expressionNotes(uint64_t part)
{
    CuArrPartContent c{ sizeof c };
    c.expressionNotes = -1;             // an older core does not write it
    return read(part, c) && c.expressionNotes >= 0 ? std::optional((int)c.expressionNotes) : std::nullopt;
}

Copies copiesOf(uint64_t part)
{
    CuArrPartContent c{ sizeof c };
    if (!read(part, c) || c.sharedPlaces < 0) return {};
    return { c.sharedPlaces == 1 ? Answer::No : Answer::Yes, c.sharedPlaces };
}

SharedParts::SharedParts()
{
    for (const TrackNames::Row& r : readTrackNames().rows) tracks_.push_back(r.track);
}

bool SharedParts::next()
{
    if (at_ >= tracks_.size()) return false;
    for (const uint64_t id : partsOf(tracks_[at_]))
        if (const std::optional<Part> p = readPart(id); p && p->notes) all_.push_back({ id, p->notes });
    return ++at_ < tracks_.size();
}

std::vector<uint64_t> SharedParts::of(uint64_t part)
{
    const auto first = [](One& one) {
        if (const std::vector<Note> notes = one.first ? std::vector<Note>() : notesOf(one.part); !notes.empty()) one.first = notes.front().id;
        return one.first;
    };
    const auto self = std::find_if(all_.begin(), all_.end(), [&](const One& o) { return o.part == part; });
    std::vector<uint64_t> others;
    if (self == all_.end()) return others;
    for (One& o : all_)
        if (o.part != part && o.notes == self->notes && first(o) && first(o) == first(*self)) others.push_back(o.part);
    return others;
}

} // namespace cunductor::host
