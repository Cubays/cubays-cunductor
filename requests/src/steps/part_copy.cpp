// {"kind":"part.copy","part":"m-..","track":"t-..","bar":17,"times":2,"shared":false,"name":"Chorus","as":"$chorus"}, or for "track"
// "tracks":["t-..","$low"]: the copies of each track are a step of their own.
#include <algorithm>
#include <utility>

#include "cunductor/counted.h"
#include "cunductor/texts.h"
#include "cunductor/song_part.h"
#include "event_thing.h"
#include "list.h"
#include "names.h"
#include "new_part.h"

namespace cunductor::requests {
namespace {

constexpr int kMaxTimes = 64;

struct Copies {
    const ThingRef from;
    const Json& as;
    std::string name;                   // "" = that of the original
    double start = 0;
    int64_t times = 1;
    bool shared = false;
    int64_t made = 0;                   // on the tracks before
};

MadeStep copiesOn(const ThingRef& track, Copies& c, TaskDraft& draft)
{
    const Thing::Plan plan = planOf(*c.from);
    const std::string called = c.name.empty() ? plan.name : c.name;
    const double length = plan.end - plan.start, end = c.start + length * (double)c.times;
    NewParts w;
    w.source = c.from;
    edit::Description& d = w.shown;
    d.warning = onTopOf(*track, c.start, end, nullptr, draft);
    for (int64_t i = 0; i < c.times; ++i) {
        const double at = c.start + length * (double)i;
        const ThingRef part = plannedPart(track, called, at, at + length, draft);
        part->copied = true;
        if (c.shared) draft.shared<PlannedLinks>()->copies.emplace_back(c.from, part);
        part->plan = Thing::Plan{ at, at + length, plan.muted, plan.notes, called };
        for (host::Note& n : part->plan->notes) {
            n.id = 0;
            n.start += at - plan.start;
            n.selected = false;
        }
        const Json as = c.as.isNull() || !c.made++ ? c.as : Json(c.as.str() + "-" + std::to_string(c.made));
        if (std::string why = callIt(as, part, draft); !why.empty()) return noStep("bad_name", std::move(why));
        w.parts.push_back(part);
        draft.touches(part);
    }
    w.shared = c.shared;
    w.make = [from = c.from, name = c.name, shared = c.shared](Thing& p) {
        host::Outcome o = shared ? host::sharePart(from->handle, p.track->handle, p.start, p.handle) : host::copyPart(from->handle, p.track->handle, p.start, p.handle);
        if (o.ok && !name.empty()) o = host::changePart(p.handle, { {}, {}, name, {} });
        if (o.ok)
            for (const host::Note& n : host::notesOf(p.handle)) p.ours.insert(n.id);
        return o;
    };
    for (double at : { c.start, end - 2 * host::kSamePlace })
        if (const auto bar = draft.bars.around(at)) w.bars.push_back(*bar);
    d.action = edit::Action::Create;
    d.noun = say("MIDI part");
    d.count = (int32_t)c.times;
    d.target = { track->label, w.parts[0]->label };
    d.title = track == c.from->track ? say("Copy part {0} on {1}", c.from->label, track->label) : say("Copy part {0} from {1} to {2}", c.from->label, c.from->track->label, track->label);
    d.wanted.text = barsOf(c.start, end, draft.bars);
    if (c.shared) d.wanted.text = say(texts::kPair, d.wanted.text, say("shared"));
    if (track->made) d.needs.push_back(track->step);
    if (c.from->made && (d.needs.empty() || d.needs[0] != c.from->step)) d.needs.push_back(c.from->step);
    const ThingRef first = w.parts[0];
    return { newParts(std::move(w), draft.edit()), {}, [first] { return atHand(*first) ? host::partId(first->handle) : std::string(); }, {}, {}, {} };
}

} // namespace

MadeStep partCopy(const Json& args, TaskDraft& draft)
{
    if (!draft.song()) return noStep("unavailable", "Parts cannot be copied here: " + host::arrangeMissing() + '.');
    const Meant source = partMeant(args["part"].str(), draft);
    if (!source.thing) return noStep(source.reason, source.why);
    const ThingRef from = source.thing;
    if (!args["track"].isNull() && !args["tracks"].isNull()) return noStep("bad_step", "Give \"track\" or \"tracks\", not both.");
    std::vector<ThingRef> tracks;
    for (const Json& ref : args["track"].isNull() ? args["tracks"].items() : std::vector<Json>{ args["track"] }) {
        const Meant track = trackMeant(ref.str(), draft);
        if (!track.thing) return noStep(track.reason, track.why);
        if (std::find(tracks.begin(), tracks.end(), track.thing) != tracks.end()) return noStep("bad_step", '"' + track.thing->name + "\" is in \"tracks\" twice.");
        tracks.push_back(track.thing);
    }
    if (tracks.empty()) tracks.push_back(from->track);
    for (const ThingRef& track : tracks)
        if ((track->made && !kindOf(track->type)->parts) || (track->handle && host::holdsParts(track->handle) != host::Holds::Parts)) return noStep("wrong_kind", "MIDI parts go on instrument, MIDI, sampler and drum tracks and into instrument stacks. " + typeOf(*track) + '.');
    const int64_t times = args["times"].intOr(args["times"].isNull() ? 1 : 0);
    if (times < 1 || times > kMaxTimes) return noStep("bad_step", "\"times\" is 1 to " + std::to_string(kMaxTimes) + '.');
    std::string name;
    if (!args["name"].isNull() && (name = cleanName(args["name"])).empty()) return noStep("bad_name", "The \"name\" of a part has 1 to " + std::to_string(kMaxName) + " characters.");

    const Thing::Plan& plan = planOf(*from);
    const bool shared = args["shared"].boolOr(false), elsewhere = std::find(tracks.begin(), tracks.end(), from->track) == tracks.end();
    // Right behind it; one that is to play along on other tracks, where it is.
    double start = elsewhere && (shared || !args["tracks"].isNull()) ? plan.start : plan.end;
    if (!args["bar"].isNull() || !args["beat"].isNull())
        if (const std::string why = readPlace(args["bar"], args["beat"].isNull() ? Json(1) : args["beat"], draft.bars, start); !why.empty()) return noStep("out_of_range", why + '.');
    if (start + (plan.end - plan.start) * (double)times > draft.song()->length + host::kSamePlace)
        return noStep("out_of_range", "The copies would end after bar " + std::to_string(draft.song()->lastBar) + ", the last one of the project. The user can make the project longer in Project Setup.");

    Copies c{ from, args["as"], name, start, times, shared };
    const size_t first = draft.step;
    std::vector<MadeStep> all;
    for (const ThingRef& track : tracks) {
        draft.step = first + all.size();
        MadeStep made = copiesOn(track, c, draft);
        if (!made.step) return made;
        all.push_back(std::move(made));
    }
    MadeStep made = std::move(all.front());
    made.rest.assign(std::make_move_iterator(all.begin() + 1), std::make_move_iterator(all.end()));
    return made;
}

} // namespace cunductor::requests
