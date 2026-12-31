#include "cunductor/song_part.h"

#include <algorithm>

#include "cunductor/texts.h"
#include "arrange_api.h"
#include "internal.h"
#include "part_numbers.h"

namespace cunductor::host {
namespace {

CuTrack handle(uint64_t track) { return (CuTrack)(uintptr_t)track; }
std::vector<uint64_t> known(const std::vector<CuArrPartId>& ids)
{
    std::vector<uint64_t> out;
    for (const CuArrPartId id : ids) out.push_back(knownPart(id));
    return out;
}

Outcome copied(int status)
{
    if (status != CU_ARR_WRONG_KIND) return outcome(status);
    return { false, shorter("one of the two tracks counts in bars and the other in seconds (its time base), so the notes would move. Make an empty part there with part.create and write the notes into it with notes.write",
                            say("the tracks have different time bases, bars and seconds")) };
}

} // namespace

Holds holdsParts(uint64_t track)
{
    const int n = A && track ? A->partList(handle(track), nullptr, 0) : CU_ARR_GONE;
    return n >= 0 ? Holds::Parts : n == CU_ARR_GONE ? Holds::Gone : Holds::NoParts;
}

std::optional<int> partCount(uint64_t track)
{
    const int n = A && track ? A->partList(handle(track), nullptr, 0) : -1;
    return n == CU_ARR_GONE ? std::nullopt : std::optional(std::max(-1, n));
}

std::vector<uint64_t> partsOf(uint64_t track)
{
    const int n = A ? A->partList(handle(track), nullptr, 0) : 0;
    if (n <= 0) return {};
    std::vector<CuArrPartId> ids((size_t)n);
    ids.resize((size_t)std::clamp(A->partList(handle(track), ids.data(), n), 0, n));
    return known(ids);
}

std::vector<uint64_t> selectedParts()
{
    if (!A || !CU_SVC_HAS_FN(CuArrangeApi, A, selectedParts)) return {};
    std::vector<CuArrPartId> ids((size_t)std::max(0, A->selectedParts(nullptr, 0)));
    if (!ids.empty()) ids.resize((size_t)std::clamp(A->selectedParts(ids.data(), (int)ids.size()), 0, (int)ids.size()));
    return known(ids);
}

Found findPart(std::string_view id, uint64_t& part)
{
    part = g_partIds.find(id);
    if (!part) return g_partIds.isOld(id) ? Found::OldId : Found::UnknownId;
    return readPart(part) ? Found::Yes : Found::Gone;
}

std::string partId(uint64_t part) { return g_partIds.idFor(part); }

std::optional<Part> readPart(uint64_t part)
{
    CuArrPart p{ sizeof p };
    if (!A || !part || A->partInfo(partNow(part), &p) != CU_ARR_OK) return std::nullopt;
    return Part{ (uint64_t)(uintptr_t)p.track, p.startPpq, p.endPpq, p.noteCount, (p.flags & CU_ARR_PART_LOCKED) != 0, (p.flags & CU_ARR_PART_MUTED) != 0, p.nameUtf8,
                 (p.flags & CU_ARR_PART_SELECTED) != 0 };
}

bool isCalled(const Part& part, const std::string& name)
{
    // Cut at a character: up to three bytes before the end of the field.
    constexpr size_t kField = sizeof CuArrPart::nameUtf8 - 1;
    return part.name == name || (part.name.size() + 3 >= kField && name.size() > kField && name.starts_with(part.name));
}

std::vector<Note> notesOf(uint64_t part)
{
    const CuArrPartId now = partNow(part);
    const int n = A ? A->noteList(now, nullptr, 0) : 0;
    if (n <= 0) return {};
    std::vector<CuArrNote> list((size_t)n);
    list.resize((size_t)std::clamp(A->noteList(now, list.data(), n), 0, n));
    std::vector<Note> out;
    out.reserve(list.size());
    for (const CuArrNote& c : list)
        out.push_back({ knownNote(c.id), c.startPpq, c.lengthPpq, c.pitch, c.velocity, c.channel, (c.flags & CU_ARR_NOTE_MUTED) != 0, (c.flags & CU_ARR_NOTE_SELECTED) != 0 });
    return out;
}

Outcome createPart(uint64_t track, double start, double end, const std::string& name, uint64_t& part)
{
    CuArrPartNew spec{ sizeof spec, 0, start, end, name.empty() ? nullptr : name.c_str() };
    return outcome(A->partCreate(H, handle(track), &spec, &part));
}

Outcome deletePart(uint64_t part) { return outcome(A->partDelete(H, partNow(part))); }

Outcome changePart(uint64_t part, const PartChange& change)
{
    if (!CU_SVC_HAS_FN(CuArrangeApi, A, partChange)) return { false, kOlderCore };
    CuArrPartChange c{ sizeof c };
    if (change.start) c.fields |= CU_ARR_CHANGE_START, c.startPpq = *change.start;
    if (change.end) c.fields |= CU_ARR_CHANGE_END, c.endPpq = *change.end;
    if (change.name) c.fields |= CU_ARR_CHANGE_NAME, c.nameUtf8 = change.name->c_str();
    if (change.muted) c.fields |= CU_ARR_CHANGE_MUTED, c.muted = *change.muted;
    return outcome(A->partChange(H, partNow(part), &c));
}

Outcome copyPart(uint64_t part, uint64_t track, double start, uint64_t& copy)
{
    if (!CU_SVC_HAS_FN(CuArrangeApi, A, partCopy)) return { false, kOlderCore };
    return copied(A->partCopy(H, partNow(part), handle(track), start, &copy));
}

Outcome cutPart(uint64_t part, double at, uint64_t& before, uint64_t& after)
{
    if (!CU_SVC_HAS_FN(CuArrangeApi, A, partCut)) return { false, kOlderCore };
    return outcome(A->partCut(H, partNow(part), at, &before, &after));
}

Outcome glueParts(const std::vector<uint64_t>& parts, uint64_t& whole)
{
    if (!CU_SVC_HAS_FN(CuArrangeApi, A, partsGlue)) return { false, kOlderCore };
    std::vector<CuArrPartId> now;
    for (const uint64_t part : parts) now.push_back(partNow(part));
    return outcome(A->partsGlue(H, now.data(), (int)now.size(), &whole));
}

Outcome sharePart(uint64_t part, uint64_t track, double start, uint64_t& copy)
{
    if (!CU_SVC_HAS_FN(CuArrangeApi, A, partCopyShared)) return { false, kOlderCore };
    return copied(A->partCopyShared(H, partNow(part), handle(track), start, &copy));
}

Outcome addNotes(uint64_t part, std::vector<Note>& notes)
{
    std::vector<CuArrNote> list(notes.size());
    std::vector<CuArrNoteId> ids(notes.size());
    for (size_t i = 0; i < notes.size(); ++i) {
        list[i] = {};
        list[i].startPpq = notes[i].start;
        list[i].lengthPpq = notes[i].length;
        list[i].pitch = (uint8_t)notes[i].pitch;
        list[i].velocity = (uint8_t)notes[i].velocity;
        list[i].channel = (uint8_t)notes[i].channel;
    }
    const Outcome o = outcome(A->notesAdd(H, partNow(part), list.data(), (int)list.size(), ids.data()));
    for (size_t i = 0; o.ok && i < notes.size(); ++i) {
        if (notes[i].id) noteIsBack(notes[i].id, ids[i]);
        else notes[i].id = ids[i];
    }
    return o;
}

Outcome changeNotes(uint64_t part, const std::vector<Note>& notes, unsigned fields)
{
    static_assert(+kPitch == +CU_ARR_NOTE_PITCH && +kVelocity == +CU_ARR_NOTE_VELOCITY && +kChannel == +CU_ARR_NOTE_CHANNEL && +kStart == +CU_ARR_NOTE_START && +kLength == +CU_ARR_NOTE_LENGTH);
    const CuArrPartId now = partNow(part);
    const NotesNow noteNow(now);
    std::vector<CuArrNote> list(notes.size());
    for (size_t i = 0; i < notes.size(); ++i)
        list[i] = { noteNow(notes[i].id), notes[i].start, notes[i].length, (uint8_t)notes[i].pitch, (uint8_t)notes[i].velocity, (uint8_t)notes[i].channel, 0, 0 };
    return outcome(A->notesChange(H, now, list.data(), (int)list.size(), fields));
}

Outcome deleteNotes(uint64_t part, const std::vector<uint64_t>& ids)
{
    const CuArrPartId now = partNow(part);
    const NotesNow noteNow(now);
    std::vector<CuArrNoteId> list;
    for (const uint64_t id : ids) list.push_back(noteNow(id));
    return outcome(A->notesDelete(H, now, list.data(), (int)list.size()));
}

} // namespace cunductor::host
