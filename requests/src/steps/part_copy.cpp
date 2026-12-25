// {"kind":"part.copy","part":"m-..","track":"t-..","bar":17,"times":2,"shared":false,"name":"Chorus","as":"$chorus"}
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

} // namespace

MadeStep partCopy(const Json& args, TaskDraft& draft)
{
    if (!draft.song()) return noStep("unavailable", "Parts cannot be copied here: " + host::arrangeMissing() + '.');
    const Meant source = partMeant(args["part"].str(), draft);
    if (!source.thing) return noStep(source.reason, source.why);
    const Meant other = args["track"].isNull() ? Meant{ source.thing->track, "", {} } : trackMeant(args["track"].str(), draft);
    if (!other.thing) return noStep(other.reason, other.why);
    const ThingRef from = source.thing, track = other.thing;
    if ((track->made && !kindOf(track->type)->parts) || (track->handle && host::holdsParts(track->handle) != host::Holds::Parts)) return noStep("wrong_kind", "MIDI parts go on instrument, MIDI, sampler and drum tracks and into instrument stacks. " + typeOf(*track) + '.');
    const int64_t times = args["times"].intOr(args["times"].isNull() ? 1 : 0);
    if (times < 1 || times > kMaxTimes) return noStep("bad_step", "\"times\" is 1 to " + std::to_string(kMaxTimes) + '.');
    std::string name;
    if (!args["name"].isNull() && (name = cleanName(args["name"])).empty()) return noStep("bad_name", "The \"name\" of a part has 1 to " + std::to_string(kMaxName) + " characters.");

    const Thing::Plan plan = planOf(*from);
    const std::string called = name.empty() ? plan.name : name;
    const double length = plan.end - plan.start;
    double start = plan.end;                    // right behind it
    if (!args["bar"].isNull() || !args["beat"].isNull())
        if (const std::string why = readPlace(args["bar"], args["beat"].isNull() ? Json(1) : args["beat"], draft.bars, start); !why.empty()) return noStep("out_of_range", why + '.');
    const bool shared = args["shared"].boolOr(false);
    if (shared && track != from->track) return noStep("bad_step", "Shared copies stay on the track of the part. Without \"shared\" the copies can go to another track.");
    if (shared && !name.empty()) return noStep("bad_step", "Shared copies are called as the part is.");
    if (shared && start < plan.start + 1.0 / 480) return noStep("out_of_range", "Shared copies go behind the part, which starts at " + placeText(plan.start, draft.bars) + '.');
    const double end = start + length * (double)times;
    if (end > draft.song()->length + host::kSamePlace)
        return noStep("out_of_range", "The copies would end after bar " + std::to_string(draft.song()->lastBar) + ", the last one of the project. The user can make the project longer in Project Setup.");

    NewParts w;
    w.source = from;
    edit::Description& d = w.shown;
    d.warning = onTopOf(*track, start, end, nullptr, draft);
    for (int64_t i = 0; i < times; ++i) {
        const double at = start + length * (double)i;
        const ThingRef part = plannedPart(track, called, at, at + length, draft);
        part->copied = true;
        part->plan = Thing::Plan{ at, at + length, plan.muted, plan.notes, called };
        for (host::Note& n : part->plan->notes) {
            n.id = 0;
            n.start += at - plan.start;
            n.selected = false;
        }
        const Json as = args["as"].isNull() || !i ? args["as"] : Json(args["as"].str() + "-" + std::to_string(i + 1));
        if (std::string why = callIt(as, part, draft); !why.empty()) return noStep("bad_name", std::move(why));
        w.parts.push_back(part);
        draft.touches(part);
    }
    w.shared = shared;
    w.make = [from, name, shared](Thing& p) {
        host::Outcome o = shared ? host::repeatPart(from->handle, p.start, true, p.handle) : host::copyPart(from->handle, p.track->handle, p.start, p.handle);
        if (o.ok && !name.empty()) o = host::changePart(p.handle, { {}, {}, name, {} });
        if (o.ok)
            for (const host::Note& n : host::notesOf(p.handle)) p.ours.insert(n.id);
        return o;
    };
    for (double at : { start, end - 2 * host::kSamePlace })
        if (const auto bar = draft.bars.around(at)) w.bars.push_back(*bar);
    d.action = edit::Action::Create;
    d.noun = say("MIDI part");
    d.count = (int32_t)times;
    d.target = { track->label, w.parts[0]->label };
    d.title = track == from->track ? say("Copy part {0} on {1}", from->label, track->label) : say("Copy part {0} from {1} to {2}", from->label, from->track->label, track->label);
    d.wanted.text = barsOf(start, end, draft.bars);
    if (shared) d.wanted.text = say(texts::kPair, d.wanted.text, say("shared"));
    if (track->made) d.needs.push_back(track->step);
    if (from->made && (d.needs.empty() || d.needs[0] != from->step)) d.needs.push_back(from->step);
    const ThingRef first = w.parts[0];
    return { newParts(std::move(w), draft.edit()), {}, [first] { return atHand(*first) ? host::partId(first->handle) : std::string(); }, {}, {}, {} };
}

} // namespace cunductor::requests
