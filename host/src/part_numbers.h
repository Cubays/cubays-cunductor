// Parts and notes that came back, see came_back.h: every call to the core that takes or gives a number of one goes through here.
#pragma once
#include <cstdint>
#include <set>

#include "arrange_api.h"

namespace cunductor::host {

CuArrPartId partNow(uint64_t part);             // for the core
uint64_t knownPart(CuArrPartId part);           // from the core
void partIsBack(uint64_t part, CuArrPartId now);
uint64_t eventNow(uint64_t event);              // of an audio event, for the core; in audio_event.cpp

uint64_t knownNote(CuArrNoteId note);
void noteIsBack(uint64_t note, CuArrNoteId now);
// The notes of one part for the core.
class NotesNow {
public:
    explicit NotesNow(CuArrPartId part);
    CuArrNoteId operator()(uint64_t note) const;

private:
    std::set<CuArrNoteId> there_;               // empty = none ever came back
};

void forgetPartNumbers();                       // the core's are over when another project becomes active

} // namespace cunductor::host
