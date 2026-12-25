// {"kind":"part.create","track":"$bass","bar":17,"bars":4,"name":"Bass line","as":"$line"}
#include "cunductor/texts.h"
#include "cunductor/song_part.h"
#include "list.h"
#include "names.h"
#include "new_part.h"

namespace cunductor::requests {

MadeStep partCreate(const Json& args, TaskDraft& draft)
{
    const std::string& on = args["track"].str();
    const int64_t bar = args["bar"].intOr(INT64_MIN), bars = args["bars"].intOr(0);
    if (on.empty() || !args["bar"].isInt() || bars < 1) return noStep("bad_step", "It needs \"track\", \"bar\" and \"bars\", with at least 1 bar.");
    if (!draft.song()) return noStep("unavailable", "Parts cannot be made here: " + host::arrangeMissing() + '.');
    const host::Song& song = *draft.song();
    if (bar < song.firstBar || bar > song.lastBar || bars > song.lastBar - bar + 1)
        return noStep("out_of_range", "The project goes from bar " + std::to_string(song.firstBar) + " to bar " + std::to_string(song.lastBar) +
                                          ". The part must lie inside; the user can make the project longer in Project Setup.");
    const Meant track = trackMeant(on, draft);
    if (!track.thing) return noStep(track.reason, track.why);
    if ((track.thing->made && !kindOf(track.thing->type)->parts) || (track.thing->handle && host::holdsParts(track.thing->handle) != host::Holds::Parts)) return noStep("wrong_kind", "MIDI parts go on instrument, MIDI, sampler and drum tracks and into instrument stacks. " + typeOf(*track.thing) + '.');
    std::string name = track.thing->name;
    if (!args["name"].isNull() && (name = cleanName(args["name"])).empty()) return noStep("bad_name", "The \"name\" of a part has 1 to " + std::to_string(kMaxName) + " characters.");

    const std::optional<host::Bar> first = draft.bars.number((int)bar), last = draft.bars.number((int)(bar + bars - 1));
    if (!first || !last) return noStep("out_of_range", "Cubase does not know that bar.");
    if (last->start + last->length > song.length + host::kSamePlace)
        return noStep("out_of_range", "The project ends in the middle of bar " + std::to_string(last->number) + ", so the part would not fit. The user can make the project longer in Project Setup.");
    const double start = first->start, end = last->start + last->length;
    Words warning = onTopOf(*track.thing, start, end, nullptr, draft);
    const ThingRef part = plannedPart(track.thing, name, start, end, draft);
    if (std::string why = callIt(args["as"], part, draft); !why.empty()) return noStep("bad_name", std::move(why));

    NewParts w;
    w.parts = { part };
    w.make = [](Thing& p) { return host::createPart(p.track->handle, p.start, p.end, p.name, p.handle); };
    w.bars = { *first, *last };
    edit::Description& d = w.shown;
    d.action = edit::Action::Create;
    d.noun = say("MIDI part");
    d.target = { track.thing->label, name };
    d.title = say("Part {0} on {1}", name, track.thing->label);
    d.wanted.text = barRange((int)bar, (int)(bar + bars - 1));
    d.warning = std::move(warning);
    if (track.thing->made) d.needs = { track.thing->step };
    draft.touches(part);
    return { newParts(std::move(w), draft.edit()), {}, [part] { return atHand(*part) ? host::partId(part->handle) : std::string(); }, {}, {}, {} };
}

} // namespace cunductor::requests
