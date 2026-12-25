#include "changes_lines.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <tuple>
#include <utility>

#include "cunductor/mixer.h"
#include "cunductor/song_track.h"

namespace cunductor::requests {
namespace {

constexpr size_t kMostOfRow = 8;        // a row with more is told as a whole: a preset has a change for each parameter

struct Line {
    int second = 0;
    Json json;                          // empty = there is nothing to tell any more
    std::optional<double> now;          // of a value that can go on
    std::string text;
    double old = 0;
    bool isSwitch = false;              // a mute or a solo
};

Json object(const std::string& what) { return Json::object().set("what", what); }
void setIf(Json& j, const char* key, const std::string& value)
{
    if (!value.empty()) j.set(key, value);
}
void setTrack(Json& j, const std::string& name, uint64_t track)
{
    setIf(j, "track", name);
    if (track) setIf(j, "track_id", host::trackId(track));
}
double shortened(double v) { return std::round(v * 1e4) / 1e4; }
void setValue(Json& j, const char* key, const std::string& text, const std::optional<double>& norm)
{
    if (!text.empty()) j.set(key, text);
    else if (norm && *norm >= 0 && *norm <= 1) j.set(std::string(key) + "_normalized", shortened(*norm));
}

class Lines {
public:
    void mixer(const HistoryRows::Row& r);
    void edit(const HistoryRows::Row& r);
    void value(const ValueChange& c);
    std::vector<Json> all(int now);


private:
    Line& add(int second, Json json) { return lines_.emplace_back(Line{ second, std::move(json) }); }
    void move(const HistoryRows::Row& r, const Moved& m);

    std::vector<Line> lines_;
    std::map<std::tuple<uint64_t, uint64_t, std::string>, size_t> last_;     // of each value
};

// A knob that shows " 1" before and after.
void tellApart(Json& j, const Moved& m, double old, double now)
{
    if (!m.parameter || !j.has("old") || (j["old"].str() != j["new"].str() && !j.has("new_normalized"))) return;
    j.set("old_normalized", shortened(old)).set("new_normalized", shortened(now));
}

void Lines::move(const HistoryRows::Row& r, const Moved& m)
{
    const auto key = std::make_tuple(m.device, m.channel, std::to_string(m.tag));
    const auto was = last_.find(key);
    if (was != last_.end() && r.row.done && m.old && m.now) {
        Line& l = lines_[was->second];
        if (l.now && std::fabs(*l.now - *m.old) < 1e-4) {
            l.now = m.now;
            l.second = r.row.second;
            setValue(l.json, "new", m.nowText, m.parameter ? m.now : std::nullopt);
            tellApart(l.json, m, l.old, *m.now);
            if (std::fabs(l.old - *m.now) < 1e-4) l.json = {}, last_.erase(was);
            return;
        }
    }
    Json j = object(m.name.empty() ? r.row.title : m.name);
    setTrack(j, m.channelName, m.track);
    if (m.parameter) setIf(j, "plugin", m.deviceName);
    else if (m.deviceName != m.channelName) setIf(j, "of", m.deviceName);
    if (m.value) {
        setValue(j, "old", m.oldText, m.parameter ? m.old : std::nullopt);      // the number of an output or a switch says nothing
        setValue(j, "new", m.nowText, m.parameter ? m.now : std::nullopt);
        if (m.old && m.now) tellApart(j, m, *m.old, *m.now);
    }
    if (!r.row.done) j.set("undone", true);
    if (m.gone) j.set("gone", true);
    Line& l = add(r.row.second, std::move(j));
    if (r.row.done && m.value && m.old && m.now) l.now = m.now, l.old = *m.old, last_[key] = lines_.size() - 1;
    else last_.erase(key);
}

void Lines::mixer(const HistoryRows::Row& r)
{
    if (r.ours) return (void)add(r.row.second, object("undid your change").set("title", r.row.title));
    std::vector<const Moved*> his;
    std::set<std::string> plugins, tracks;
    for (const Moved& m : r.moves) {
        if (m.ours) continue;
        // A moved insert is two of these, the slot it left and the new one, and they read the same.
        if (!m.value && std::any_of(his.begin(), his.end(), [&](const Moved* h) { return !h->value && h->channel == m.channel && h->name == m.name; })) continue;
        his.push_back(&m);
        tracks.insert(m.channelName);
        if (m.parameter) plugins.insert(m.deviceName);
    }
    if (!his.empty() && his.size() <= kMostOfRow) {
        for (const Moved* m : his) move(r, *m);
        return;
    }
    Json j = object(his.empty() ? r.row.title : "values changed");
    if (!his.empty()) j.set("title", r.row.title).set("count", (int64_t)his.size());
    if (tracks.size() == 1) setTrack(j, *tracks.begin(), his[0]->track);
    if (plugins.size() == 1) setIf(j, "plugin", *plugins.begin());
    if (!r.row.done) j.set("undone", true);
    add(r.row.second, std::move(j));
}

void Lines::edit(const HistoryRows::Row& r)
{
    if (r.ours) return (void)add(r.row.second, object(r.row.done ? "did your change again" : "undid your change").set("title", r.row.title));
    for (size_t i = 0; i < r.items.size() && i < kMostOfRow; ++i) {
        const host::EditItem& item = r.items[i];
        Json j = object(item.what).set("title", r.row.title);
        if (item.count > 1) j.set("count", item.count);
        const bool isTrack = item.what.starts_with("track");
        if (isTrack) setTrack(j, item.name, item.track);
        else {
            setIf(j, "name", item.name);
            setIf(j, "part", item.part);
            setTrack(j, item.trackName, item.track);
        }
        setIf(j, "old_name", item.oldName);
        setIf(j, "from_track", item.fromTrack);
        if (!r.row.done) j.set("undone", true);
        if (i + 1 == kMostOfRow && r.items.size() > kMostOfRow) j.set("and_more", (int64_t)(r.items.size() - kMostOfRow));
        add(r.row.second, std::move(j));
    }
    if (!r.items.empty()) return;
    Json j = object(r.row.title);
    if (!r.row.done) j.set("undone", true);
    add(r.row.second, std::move(j));
}

void Lines::value(const ValueChange& c)
{
    const auto key = std::make_tuple(c.device, c.channel, c.what);
    if (const auto was = last_.find(key); was != last_.end()) {
        Line& l = lines_[was->second];
        l.second = c.second;
        if (l.json["old"].str() != c.now) return (void)l.json.set("new", c.now);
        l.json = {};
        last_.erase(was);
        return;
    }
    Json j = object(c.what);
    setTrack(j, c.track, host::trackOf(c.channel));
    if (c.what == "sound") setIf(j, "plugin", c.plugin);
    setIf(j, "old", c.old);
    j.set("new", c.now);
    add(c.second, std::move(j)).isSwitch = c.what == "mute" || c.what == "solo";
    last_[key] = lines_.size() - 1;
}

std::vector<Json> Lines::all(int now)
{
    std::erase_if(lines_, [](const Line& l) { return l.json.isNull(); });
    const auto age = [&](const Line& l) { return (now - l.second + 24 * 60 * 60) % (24 * 60 * 60); };     // over midnight too
    std::stable_sort(lines_.begin(), lines_.end(), [&](const Line& a, const Line& b) { return age(a) > age(b); });
    std::vector<Json> out;
    const Line* before = nullptr;
    for (Line& l : lines_) {
        const Line* const last = std::exchange(before, &l);
        if (last && last->isSwitch && l.isSwitch && last->second == l.second && out.back()["what"].str() == l.json["what"].str() && out.back()["new"].str() == l.json["new"].str()) {
            Json& one = out.back();             // one click of his can be the mute of a whole group
            if (!one.has("tracks")) one = object(one["what"].str()).set("tracks", Json::array().push(one["track"])).set("old", one["old"]).set("new", one["new"]).set("at", one["at"]);
            Json tracks = one["tracks"];
            one.set("tracks", tracks.push(l.json["track"]));
            continue;
        }
        l.json.set("at", timeText(l.second));
        out.push_back(l.json);
    }
    return out;
}

} // namespace

std::string timeText(int s)
{
    char time[16];
    snprintf(time, sizeof time, "%02d:%02d:%02d", s / 3600 % 24, s / 60 % 60, s % 60);
    return time;
}

std::vector<Json> changeLines(const Changes& c, int now)
{
    Lines lines;
    for (const HistoryRows::Row& r : c.mixer) lines.mixer(r);
    for (const HistoryRows::Row& r : c.edit) lines.edit(r);
    for (const ValueChange& v : c.values) lines.value(v);
    return lines.all(now);
}

} // namespace cunductor::requests
