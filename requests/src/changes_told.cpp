#include "changes_told.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <utility>

#include "changes_places.h"
#include "cunductor/audio_event.h"
#include "cunductor/song_track.h"

namespace cunductor::requests {
namespace {

using Kind = ChangeLine::Kind;
using Group = std::vector<const ChangeLine*>;       // the oldest first

constexpr int kDay = 24 * 60 * 60;
constexpr int kMoments[] = { 60, 10 * 60, kDay };   // seconds between two that are one: the next one when there are too many lines
constexpr size_t kMostNames = 8;

// Changes of the same key can be one line, "" = this one cannot.
std::string keyOf(const ChangeLine& c, bool knobs)
{
    const std::string how = std::string(c.undone ? "undone" : "") + (c.during ? " during" : "");
    if (c.moved) return knobs && !c.knobOf.empty() ? "\n" + how + '\n' + std::to_string(c.trackId) + '\n' + c.track + '\n' + c.knobOf : std::string();
    return c.what + '\n' + how + '\n' + c.title + '\n' + c.values.dump();
}

std::vector<Group> grouped(const std::vector<ChangeLine>& all, int moment, bool knobs)
{
    std::vector<Group> groups;
    std::map<std::string, size_t> open;
    for (const ChangeLine& c : all) {
        const std::string key = keyOf(c, knobs);
        const auto at = key.empty() ? open.end() : open.find(key);
        if (at != open.end() && (c.second - groups[at->second].back()->second + kDay) % kDay <= moment) {
            groups[at->second].push_back(&c);
            continue;
        }
        if (!key.empty()) open[key] = groups.size();
        groups.push_back({ &c });
    }
    return groups;
}

// The things with a name it is about: the track's id and name, the name, and how many of that one. The same one can be in it several times, once for each row.
using Thing = std::tuple<uint64_t, std::string, std::string>;
std::map<Thing, size_t> namedIn(const Group& g)
{
    std::map<std::pair<Thing, size_t>, size_t> rows;
    std::map<Thing, size_t> all;
    for (const ChangeLine* c : g) {
        if (c->count) continue;
        const Thing thing{ c->trackId, c->track, c->name };
        all[thing] = std::max(all[thing], ++rows[{ thing, c->row }]);
    }
    return all;
}
size_t thingsIn(const Group& g)
{
    size_t all = 0;
    for (const auto& [thing, count] : namedIn(g)) all += count;
    for (const ChangeLine* c : g) all += (size_t)c->count;
    return all;
}

// "Bass" as `one`, several of them as `many`.
void setNames(Json& j, const char* one, const char* many, const Group& g, std::string (*of)(const ChangeLine&))
{
    std::vector<std::string> all;
    for (const ChangeLine* c : g)
        if (std::string s = of(*c); !s.empty() && std::find(all.begin(), all.end(), s) == all.end()) all.push_back(std::move(s));
    if (all.size() == 1) j.set(one, all[0]);
    if (all.size() < 2) return;
    Json names = Json::array();
    for (size_t i = 0; i < all.size() && i < kMostNames; ++i) names.push(all[i]);
    if (all.size() > kMostNames) names.push("and " + std::to_string(all.size() - kMostNames) + " more");
    j.set(many, std::move(names));
}

std::string inDb(double volume)
{
    char text[32];
    snprintf(text, sizeof text, volume == 0 ? "%.1f dB" : "%+.1f dB", volume);
    return volume <= host::kSilence ? "-oo dB" : text;
}

struct Line {
    Group of;
    int order = 1;                      // 0 = louder, 1 = deleted, muted or unmuted, 2 = the rest
    std::vector<ChangePlaces::Thing> places;
    std::string now;                    // the volume of an audio event
};

// The events that have another volume than 0 dB: of several of one name nothing says which one it was.
void lookAtVolume(Line& l)
{
    std::set<double> volumes;
    std::vector<ChangePlaces::Thing> set;
    for (const ChangePlaces::Thing& t : l.places)
        if (t.volume != 0) set.push_back(t), volumes.insert(t.volume);
    if (l.places.empty()) return;
    if (!set.empty()) l.places = std::move(set);
    if (volumes.empty()) volumes.insert(0);
    size_t n = 0;
    for (auto v = volumes.rbegin(); v != volumes.rend() && n < kMostNames; ++v, ++n) l.now += (l.now.empty() ? "" : ", ") + inDb(*v);
    if (*volumes.rbegin() > 0) l.order = 0;
}

Line lineOf(Group g, ChangePlaces& places)
{
    Line l{ std::move(g) };
    const ChangeLine& c = *l.of.back();
    const bool muted = c.kind == Kind::Muted || c.kind == Kind::Unmuted;
    l.order = c.undone || c.during ? 2 : c.louder ? 0 : muted || c.kind == Kind::Deleted ? 1 : 2;
    if (c.moved || c.undone) return l;
    std::map<std::pair<uint64_t, std::string>, size_t> named;
    if (c.kind != Kind::Deleted)
        for (const auto& [thing, count] : namedIn(l.of))
            if (!std::get<2>(thing).empty()) named[{ std::get<0>(thing), std::get<2>(thing) }] = count;
    for (const ChangeLine* x : l.of)
        if (!x->part.empty()) named[{ x->trackId, x->part }] = 1;
    for (const auto& [thing, count] : named) {
        const std::vector<ChangePlaces::Thing> there = places.called(thing.first, thing.second);
        if (there.size() > count && c.kind != Kind::EventVolume) {     // which of them it was nothing says
            l.places.clear();
            break;
        }
        l.places.insert(l.places.end(), there.begin(), there.end());
    }
    if (c.kind == Kind::EventVolume) lookAtVolume(l);
    return l;
}

Json told(const Line& l, ChangePlaces& places)
{
    const ChangeLine &first = *l.of.front(), &last = *l.of.back();
    const bool knobs = last.moved && l.of.size() > 1;
    Json j = Json::object().set("what", knobs ? "parameters moved" : last.what);
    const size_t things = knobs ? 0 : thingsIn(l.of);
    size_t listed = 0;
    std::set<size_t> rows;
    for (const ChangeLine* c : l.of) listed += std::max(1, c->count), rows.insert(c->row);
    if (things > 1) j.set("count", (int64_t)things);
    if (!knobs && rows.size() > 1 && listed > things) j.set("times", (int64_t)rows.size());
    if (knobs) setNames(j, "name", "names", l.of, [](const ChangeLine& c) { return c.what; });
    else setNames(j, "name", "names", l.of, [](const ChangeLine& c) { return c.name; });
    setNames(j, "part", "parts", l.of, [](const ChangeLine& c) { return c.part; });
    setNames(j, "track", "tracks", l.of, [](const ChangeLine& c) { return c.track; });
    if (last.trackId && std::all_of(l.of.begin(), l.of.end(), [&](const ChangeLine* c) { return c->trackId == last.trackId; })) j.set("track_id", host::trackId(last.trackId));
    if (const auto bars = places.bars(l.places)) j.set("from_bar", bars->first).set("to_bar", bars->second);
    if (knobs) j.set("plugin", last.knobOf);
    else for (const Json::Member& m : last.values.members()) j.set(m.first, m.second);
    if (!l.now.empty()) j.set("now", l.now);
    if (!last.title.empty()) j.set("title", last.title);
    if (last.undone) j.set("undone", true);
    if (first.second != last.second) j.set("from", timeText(first.second));
    j.set("at", timeText(last.second));
    if (last.during) j.set("during_task", true);
    return j;
}

} // namespace

ChangesTold tellChanges(const std::vector<ChangeLine>& all, int now, size_t most)
{
    std::vector<Group> groups;
    for (const int moment : kMoments)
        if (groups = grouped(all, moment, moment != kMoments[0]); groups.size() <= most) break;
    ChangePlaces places;
    std::vector<Line> lines;
    for (Group& g : groups) lines.push_back(lineOf(std::move(g), places));
    const auto age = [&](const Line& l) { return (now - l.of.back()->second + kDay) % kDay; };
    std::reverse(lines.begin(), lines.end());               // of one second the later row first
    std::stable_sort(lines.begin(), lines.end(), [&](const Line& a, const Line& b) { return a.order != b.order ? a.order < b.order : age(a) < age(b); });

    ChangesTold out;
    std::map<std::string, size_t> left;
    for (const Line& l : lines) {
        if (out.lines.size() < most) out.lines.push_back(told(l, places));
        else ++out.more, left[l.of.back()->what] += thingsIn(l.of);
    }
    for (const auto& [what, count] : left) out.left.set(what, (int64_t)count);
    return out;
}

void setChanges(Json& reply, const char* key, ChangesTold told)
{
    Json lines = Json::array();
    for (Json& l : told.lines) lines.push(std::move(l));
    reply.set(key, std::move(lines));
    if (told.more) reply.set("more", (int64_t)told.more).set("not_shown", std::move(told.left));
}

} // namespace cunductor::requests
