#include "outside.h"

namespace cunductor::requests {

std::function<Json()> outsideNotes(ThingRef part, std::shared_ptr<const bool> wrote)
{
    return [part = std::move(part), wrote = std::move(wrote)] {
        Json out = Json::object();
        if (!*wrote || !atHand(*part)) return out;
        const std::optional<host::Part> p = host::readPart(part->handle);
        if (!p) return out;
        int64_t n = 0;
        for (const host::Note& note : host::notesOf(part->handle)) n += !inPart(note, p->start, p->end);
        if (n) out.set("notes_outside_the_part_not_heard", n);
        return out;
    };
}

} // namespace cunductor::requests
