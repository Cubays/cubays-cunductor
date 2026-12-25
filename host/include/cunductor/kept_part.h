// A copy of a part that is about to be deleted, for when Cubase's own Undo cannot bring that one back any more. It is in no
// project and takes up memory, so it ends with this object; the core drops it when another project becomes active. UI thread.
#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "cunductor/song.h"
#include "cunductor/song_part.h"

namespace cunductor::host {

class KeptPart {
public:
    static bool can();                                      // false = this core is older
    static std::unique_ptr<KeptPart> of(uint64_t part);     // with all that is in it; null = it could not be copied

    ~KeptPart();
    KeptPart(const KeptPart&) = delete;
    KeptPart& operator=(const KeptPart&) = delete;

    // Within an edit, see song.h: where it was in time, in the version of the track that is active. As often as needed. To Cubase it is
    // another part with other notes; here all of them keep their numbers.
    Outcome writeAgain(uint64_t track) const;

private:
    KeptPart(uint64_t id, uint64_t part) : id_(id), part_(part), notes_(notesOf(part)) {}
    const uint64_t id_, part_;
    const std::vector<Note> notes_;
};

} // namespace cunductor::host
