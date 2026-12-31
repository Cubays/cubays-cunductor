#include "changes_lines.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string_view>
#include <tuple>
#include <utility>

namespace cunductor::requests {
namespace {

using Kind = ChangeLine::Kind;

constexpr size_t kMostOfRow = 8;        // a row of the mixer with more is told as a whole: a preset has a change for each parameter

struct Line {
    ChangeLine is;
    bool gone = false;                  // there is nothing to tell any more
    std::optional<double> now;          // of a value that can go on
    double old = 0;
};

void setIf(Json& j, const char* key, const std::string& value)
{
    if (!value.empty()) j.set(key, value);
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
    std::vector<ChangeLine> all(int now);

private:
    ChangeLine& add(const HistoryRows::Row& r, std::string what);
    void move(const HistoryRows::Row& r, const host::MixChange& m);

    std::vector<Line> lines_;
    size_t rows_ = 0;
    std::map<std::tuple<uint64_t, uint64_t, uint32_t>, size_t> last_;     // of each value
};

ChangeLine& Lines::add(const HistoryRows::Row& r, std::string what)
{
    ChangeLine l;
    l.second = r.row.second;
    l.row = rows_;
    l.what = std::move(what);
    l.undone = !r.row.done;
    l.during = r.during;
    return lines_.emplace_back(Line{ std::move(l) }).is;
}

// A knob that shows " 1" before and after.
void tellApart(Json& j, const host::MixChange& m, double old, double now)
{
    if (!m.parameter || !j.has("old") || (j["old"].str() != j["new"].str() && !j.has("new_normalized"))) return;
    j.set("old_normalized", shortened(old)).set("new_normalized", shortened(now));
}

void Lines::move(const HistoryRows::Row& r, const host::MixChange& m)
{
    const auto key = std::make_tuple(m.device, m.channel, m.tag);
    const auto was = last_.find(key);
    if (was != last_.end() && r.row.done && m.old && m.now) {
        Line& l = lines_[was->second];
        if (l.is.during == r.during && l.now && std::fabs(*l.now - *m.old) < 1e-4) {
            l.now = m.now;
            l.is.second = r.row.second;
            l.is.louder = *m.now > l.old;
            setValue(l.is.values, "new", m.nowText, m.parameter ? m.now : std::nullopt);
            tellApart(l.is.values, m, l.old, *m.now);
            if (std::fabs(l.old - *m.now) < 1e-4) l.gone = true, last_.erase(was);
            return;
        }
    }
    ChangeLine& c = add(r, m.name.empty() ? r.row.title : m.name);
    Json& j = c.values;
    c.track = m.channelName;
    c.trackId = m.track;
    c.moved = m.value;
    if (m.parameter) setIf(j, "plugin", c.knobOf = m.deviceName);
    else if (m.deviceName != m.channelName) setIf(j, "of", m.deviceName);
    if (m.value) {
        setValue(j, "old", m.oldText, m.parameter ? m.old : std::nullopt);      // the number of an output or a switch says nothing
        setValue(j, "new", m.nowText, m.parameter ? m.now : std::nullopt);
        if (m.old && m.now) tellApart(j, m, *m.old, *m.now);
    }
    if (m.fader) c.kind = Kind::Level, c.louder = m.old && m.now && *m.now > *m.old;
    if (m.gone) j.set("gone", true);
    if (r.row.done && m.value && m.old && m.now) lines_.back().now = m.now, lines_.back().old = *m.old, last_[key] = lines_.size() - 1;
    else last_.erase(key);
}

void Lines::mixer(const HistoryRows::Row& r)
{
    ++rows_;
    std::vector<const host::MixChange*> moved;
    std::set<std::string> plugins, tracks;
    for (const host::MixChange& m : r.moves) {
        // A moved insert is two of these, the slot it left and the new one, and they read the same.
        if (!m.value && std::any_of(moved.begin(), moved.end(), [&](const host::MixChange* h) { return !h->value && h->channel == m.channel && h->name == m.name; })) continue;
        moved.push_back(&m);
        tracks.insert(m.channelName);
        if (m.parameter) plugins.insert(m.deviceName);
    }
    if (!moved.empty() && moved.size() <= kMostOfRow) {
        for (const host::MixChange* m : moved) move(r, *m);
        return;
    }
    ChangeLine& c = add(r, moved.empty() ? r.row.title : "values changed");
    if (!moved.empty()) c.title = r.row.title, c.count = (int)moved.size();
    if (tracks.size() == 1) c.track = *tracks.begin(), c.trackId = moved[0]->track;
    if (plugins.size() == 1) setIf(c.values, "plugin", *plugins.begin());
}

void Lines::edit(const HistoryRows::Row& r)
{
    ++rows_;
    if (r.items.empty()) {
        add(r, r.row.title);
        return;
    }
    const host::Titled says = host::titled(r.row.title);
    for (const host::EditItem& item : r.items) {
        ChangeLine& c = add(r, item.what);
        c.title = r.row.title;
        if (item.what.ends_with("deleted")) c.kind = Kind::Deleted;
        if (constexpr std::string_view changed = "changed"; item.what.ends_with(changed) && says != host::Titled::Other) {
            const std::string thing = item.what.substr(0, item.what.size() - changed.size());
            c.kind = says == host::Titled::Muted ? Kind::Muted : says == host::Titled::Unmuted ? Kind::Unmuted : Kind::EventVolume;
            c.what = thing + (c.kind == Kind::Muted ? "muted" : c.kind == Kind::Unmuted ? "unmuted" : "volume changed");
            c.title.clear();
        }
        c.trackId = item.track;
        c.part = item.part;
        const bool isTrack = item.what.starts_with("track");
        c.track = isTrack ? item.name : item.trackName;
        if (!isTrack) c.name = item.name;
        if (!isTrack && item.name.empty()) c.count = item.count;
        setIf(c.values, "old_name", item.oldName);
        setIf(c.values, "from_track", item.fromTrack);
    }
}

std::vector<ChangeLine> Lines::all(int now)
{
    const auto age = [&](const Line& l) { return (now - l.is.second + 24 * 60 * 60) % (24 * 60 * 60); };     // over midnight too
    std::erase_if(lines_, [](const Line& l) { return l.gone; });
    std::stable_sort(lines_.begin(), lines_.end(), [&](const Line& a, const Line& b) { return age(a) > age(b); });
    std::vector<ChangeLine> out;
    for (Line& l : lines_) out.push_back(std::move(l.is));
    return out;
}

} // namespace

std::string timeText(int s)
{
    char time[16];
    snprintf(time, sizeof time, "%02d:%02d:%02d", s / 3600 % 24, s / 60 % 60, s % 60);
    return time;
}

std::vector<ChangeLine> changeLines(const std::vector<HistoryRows::Row>& mixer, const std::vector<HistoryRows::Row>& edit, int now)
{
    Lines lines;
    for (const HistoryRows::Row& r : mixer) lines.mixer(r);
    for (const HistoryRows::Row& r : edit) lines.edit(r);
    return lines.all(now);
}

} // namespace cunductor::requests
