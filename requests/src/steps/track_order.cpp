#include "track_order.h"

#include <algorithm>
#include <utility>

#include "cunductor/song_track.h"
#include "cunductor/texts.h"
#include "list.h"

namespace cunductor::requests {
namespace {

using Row = RowOrder::Row;

RowOrder& orderOf(TaskDraft& draft)
{
    RowOrder& order = *draft.order;
    if (std::exchange(order.read, true)) return order;
    for (const auto& row : draft.tracks().rows) order.after.push_back({ row.track, nullptr, { row.folder, nullptr, false }, row.upper });
    order.before = order.after;
    return order;
}

bool isRow(const Row& row, const ThingRef& t) { return t->made ? row.thing == t : row.handle == t->handle; }

std::vector<Row>::iterator rowOf(const ThingRef& t, std::vector<Row>& rows)
{
    const auto at = std::find_if(rows.begin(), rows.end(), [&](const Row& r) { return isRow(r, t); });
    if (at != rows.end()) at->thing = t;
    return at;
}

ThingRef thingOf(Row& row, TaskDraft& draft)
{
    if (!row.thing) row.thing = trackMeant(host::trackId(row.handle), draft).thing;
    return row.thing;
}

ThingRef folderThing(const RowOrder::In& in, TaskDraft& draft)
{
    return in.made ? in.made : in.folder ? trackMeant(host::trackId(in.folder), draft).thing : nullptr;
}

bool onTop(const RowOrder::In& in) { return in == RowOrder::In{}; }

// The next one he sees below it in the same folder; `without` is taken out of the list first.
ThingRef nextOf(const ThingRef& t, const ThingRef& without, TaskDraft& draft)
{
    std::vector<Row>& rows = orderOf(draft).after;
    const auto at = rowOf(t, rows);
    if (at == rows.end()) return nullptr;
    const RowOrder::In in = at->in;
    const bool upper = at->upper;
    const auto next = std::find_if(at + 1, rows.end(), [&](const Row& r) { return r.in == in && (r.upper == upper || !onTop(in)) && !(without && isRow(r, without)); });
    return next == rows.end() ? nullptr : thingOf(*next, draft);
}

// Whether it is in the upper part of a divided track list, or would be there on the top level. A new one is not.
bool isUpper(const ThingRef& t, TaskDraft& draft)
{
    std::vector<Row>& rows = orderOf(draft).after;
    const auto at = t ? rowOf(t, rows) : rows.end();
    return at != rows.end() && onTop(at->in) && at->upper;
}

bool isStack(const ThingRef& folder) { return folder && folder->type == "instrument_stack"; }

// `folder` is `t`, or lies in it.
bool isIn(ThingRef folder, const ThingRef& t, TaskDraft& draft)
{
    std::vector<Row>& rows = orderOf(draft).after;
    for (size_t deep = 0; folder && deep <= rows.size(); ++deep) {
        if (folder == t) return true;
        const auto at = rowOf(folder, rows);
        folder = at == rows.end() ? nullptr : folderThing(at->in, draft);
    }
    return false;
}

PlaceMeant noPlace(const char* reason, std::string why) { return { std::nullopt, reason, std::move(why) }; }

} // namespace

TrackPlace placeOf(const ThingRef& track, TaskDraft& draft)
{
    std::vector<Row>& rows = orderOf(draft).after;
    const auto at = rowOf(track, rows);
    if (at == rows.end()) return {};
    const RowOrder::In in = at->in;
    return { in, folderThing(in, draft), nextOf(track, nullptr, draft) };
}

PlaceMeant placeMeant(const Json& args, const ThingRef& moving, const TrackPlace& otherwise, TaskDraft& draft)
{
    const std::string &above = args["above"].str(), &below = args["below"].str(), &folder = args["folder"].str();
    const int given = !args["above"].isNull() + !args["below"].isNull() + !args["folder"].isNull();
    if (given > 1) return noPlace("bad_step", "Only one of \"above\", \"below\" and \"folder\" can say the place.");
    TrackPlace to = otherwise;
    if (!args["folder"].isNull()) {
        to = {};
        if (folder != "none") {
            const Meant f = trackMeant(folder, draft);
            if (!f.thing) return noPlace(f.reason, f.why);
            if (!f.thing->isFolder) return noPlace("wrong_kind", '"' + f.thing->name + "\" is no folder. track.create makes one with \"type\": \"folder\".");
            to.folder = f.thing;
            if (f.thing->made) to.in.made = f.thing;
            else to.in.folder = f.thing->handle;
        }
    } else if (given) {
        const Meant beside = trackMeant(above.empty() ? below : above, draft);
        if (!beside.thing) return noPlace(beside.reason, beside.why);
        if (beside.thing == moving) return noPlace("bad_step", "A track cannot go above or below itself.");
        to = placeOf(beside.thing, draft);
        if (to.in.own)
            return noPlace("own_folder", '"' + beside.thing->name + "\" goes into the folder Cubase keeps for new " + kindOf(beside.thing->type)->word +
                                             "s, so nothing can be put next to it yet. Say its place in track.create, then others can go next to it.");
        if (const bool upper = isUpper(beside.thing, draft); onTop(to.in) && upper != isUpper(moving, draft))
            return noPlace("other_part", "The user has divided the track list: \"" + beside.thing->name + "\" is in the " + (upper ? "upper" : "lower") + " part, " + (moving ? "this track" : "a new track") +
                                             " in the other one. Only the user can take a track across, with \"Toggle Track List\" in its context menu.");
        to.above = above.empty() ? nextOf(beside.thing, moving, draft) : beside.thing;
    }
    if (moving && moving->isFolder && isIn(to.folder, moving, draft)) return noPlace("bad_step", "A folder cannot go into itself.");
    const TrackPlace from = moving ? placeOf(moving, draft) : TrackPlace{};
    if (!(from.in == to.in) && (isStack(from.folder) || isStack(to.folder)))
        return noPlace("wrong_kind", "Tracks cannot be put into an instrument stack or taken out of it here: that changes what the stack plays. The user has to do it.");
    return { std::move(to), {}, {} };
}

void putInOrder(const ThingRef& track, const TrackPlace& to, TaskDraft& draft)
{
    std::vector<Row>& rows = orderOf(draft).after;
    const bool upper = isUpper(track, draft) && onTop(to.in);
    std::erase_if(rows, [&](const Row& r) { return isRow(r, track); });
    const auto at = to.above ? rowOf(to.above, rows) : rows.end();
    rows.insert(at, { track->handle, track, to.in, upper });
    if (to.folder) to.folder->inside.push_back(track);
}

void takeOutOfOrder(uint64_t track, TaskDraft& draft)
{
    std::erase_if(orderOf(draft).after, [&](const Row& r) { return r.handle == track; });
}

std::vector<std::string> namesInside(const ThingRef& folder, TaskDraft& draft)
{
    std::vector<std::string> names;
    for (const Row& r : orderOf(draft).after) {
        if (folder->made ? r.in.made != folder : r.in.folder != folder->handle) continue;
        const std::vector<host::TrackNames::Row>& all = draft.tracks().rows;
        const auto row = std::find_if(all.begin(), all.end(), [&](const auto& a) { return a.track == r.handle; });
        names.push_back(r.thing ? r.thing->name : row == all.end() ? std::string() : row->name);
    }
    return names;
}

Words wordsFor(const TrackPlace& place)
{
    if (place.in.own) return say("in the folder for its kind");
    if (place.above) return place.folder ? say("above {0} in {1}", place.above->label, place.folder->label) : say("above {0}", place.above->label);
    return place.folder ? say("at the end of {0}", place.folder->label) : say("at the end of the track list");
}

} // namespace cunductor::requests
