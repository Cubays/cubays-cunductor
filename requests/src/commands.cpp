#include "commands.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <sstream>
#include <string_view>

#include "refused_commands.h"

namespace cunductor::requests {
namespace {

constexpr int kDeep = 8;                // macros in macros
constexpr size_t kMostSteps = 30;       // of a macro, in the list

// Letters of other alphabets have to be written as Cubase writes them.
std::string lower(std::string s)
{
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

bool isIn(const RefusedCommand& r, const host::Command& c) { return c.category == r.category && (std::string_view(r.name) == "*" || c.name == r.name); }

// The names tell of most that they open something, also of one that a later Cubase brings.
bool opens(const host::Command& c)
{
    const std::string_view name = c.name;
    const auto dots = [](std::string_view s) { return s.ends_with("...") || s.ends_with("\xE2\x80\xA6"); };
    if (dots(name) || dots(c.nameShown)) return true;
    if (name.ends_with(" in Lower Zone")) return false;
    const size_t of = name.find(": ");
    const auto begins = [&](std::string_view word) { return name.starts_with(word) || (of != name.npos && name.substr(of + 2).starts_with(word)); };
    return begins("Open") || begins("Rename") || name.ends_with("Setup") || name.ends_with(" Settings") || name.ends_with("Dialog");
}

const char* reasonOf(const host::Command& c)
{
    if (std::any_of(std::begin(kNotRefused), std::end(kNotRefused), [&](const RefusedCommand& r) { return isIn(r, c); })) return nullptr;
    const auto r = std::find_if(std::begin(kRefused), std::end(kRefused), [&](const RefusedCommand& one) { return isIn(one, c); });
    if (r == std::end(kRefused) && (c.macro || !opens(c))) return nullptr;      // a macro is called as he likes
    switch (r == std::end(kRefused) ? Refused::Window : r->why) {
    case Refused::Window: return "it opens a window, a dialog or a text field that waits for the user";
    case Refused::Project: return "it opens, saves, closes, imports or exports something, or ends Cubase";
    case Refused::Recording: return "it starts a recording";
    case Refused::Own: return "it belongs to Cubays or one of its mods";
    case Refused::Undo: return "it takes back or does again the last change, whoever made it. cunductor_put_back takes back a round of Cunductor";
    }
    return nullptr;
}

std::string whyNotRun(const host::Command& c, int deep)
{
    if (const char* why = reasonOf(c)) return why;
    if (!c.macro) return {};
    if (!deep) return "it is a macro with macros in it, too deep to look through";
    const std::vector<host::Command> steps = host::commandsOf(c);
    if (steps.empty()) return "it is a macro without a command that Cubase knows";
    for (const host::Command& step : steps)
        if (const std::string why = whyNotRun(step, deep - 1); !why.empty()) return "it is a macro with " + commandId(step) + " in it: " + why;
    return {};
}

int firstRowMs(const host::Command& c, int deep)
{
    int ms = c.category == "Process" ? 300000 : c.category == "Direct Offline Processing" && c.name.starts_with("Favorite") ? 5000 : 0;
    if (c.macro && deep)
        for (const host::Command& step : host::commandsOf(c)) ms = std::max(ms, firstRowMs(step, deep - 1));
    return ms;
}

std::string placeOf(const host::Command& c, int deep)
{
    for (const std::string_view editor : { "Score Editor", "Sample Editor", "Pattern Editor", "Crossfade Editor", "Beat Designer" })
        if (c.category == editor) return "the " + c.category;
    if (c.category == "Mixer" || c.category == "MixConsole Snapshots") return "the MixConsole";
    if (c.category == "Media" || c.category == "MediaList" || c.category == "MediaInspector") return "the MediaBay or the Pool";
    for (const std::string_view editor : { "Drum Editor", "List Editor" })
        if (c.name.starts_with(editor)) return "the " + std::string(editor);
    if (c.category == "MIDI" && (c.name.find("Lane") != c.name.npos || c.name.ends_with("In Editor"))) return "a MIDI editor";
    if (c.category == "Focus" || c.category == "Navigate") return "what it is to move in";
    if (c.macro && deep)
        for (const host::Command& step : host::commandsOf(c))
            if (std::string place = placeOf(step, deep - 1); !place.empty()) return place;
    return {};
}

} // namespace

std::string commandId(const host::Command& c) { return c.category + '/' + c.name; }

std::optional<host::Command> commandCalled(const std::string& id)
{
    for (host::Command& c : host::commands())
        if (commandId(c) == id) return std::move(c);
    return std::nullopt;
}

std::vector<host::Command> commandsWith(const std::string& words)
{
    std::vector<std::string> all;
    std::istringstream in(lower(words));
    for (std::string word; in >> word;) all.push_back(word);
    std::vector<std::pair<int, host::Command>> hits;
    for (host::Command& c : host::commands()) {
        const std::string name = lower(c.name), shown = lower(c.nameShown), whole = lower(c.category) + ' ' + name + '\n' + lower(c.categoryShown) + ' ' + shown;
        const auto holds = [&](const std::string& text) { return std::all_of(all.begin(), all.end(), [&](const std::string& w) { return text.find(w) != text.npos; }); };
        if (!holds(whole)) continue;
        const std::string wanted = lower(words);
        const int rank = name == wanted || shown == wanted ? 0 : name.starts_with(wanted) || shown.starts_with(wanted) ? 1 : holds(name) || holds(shown) ? 2 : 3;
        hits.emplace_back(rank, std::move(c));
    }
    std::stable_sort(hits.begin(), hits.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<host::Command> out;
    for (auto& [rank, c] : hits) out.push_back(std::move(c));
    return out;
}

std::string whyNotRun(const host::Command& c) { return whyNotRun(c, kDeep); }
int firstRowMs(const host::Command& c) { return firstRowMs(c, kDeep); }
std::string placeOf(const host::Command& c) { return placeOf(c, kDeep); }

Json commandList(const Json& args)
{
    const int64_t first = std::clamp<int64_t>(args["first"].intOr(1), 1, 1000000), max = std::clamp<int64_t>(args["max"].intOr(25), 1, 100);
    const std::vector<host::Command> all = commandsWith(args["words"].str());
    Json list = Json::array();
    for (int64_t i = first - 1; i < (int64_t)all.size() && i < first - 1 + max; ++i) {
        const host::Command& c = all[(size_t)i];
        Json j = Json::object().set("id", commandId(c));
        if (c.nameShown != c.name || c.categoryShown != c.category) j.set("shown", c.categoryShown + ": " + c.nameShown);
        if (!c.keys.empty()) j.set("keys", c.keys);
        if (c.macro) {
            Json runs = Json::array();
            const std::vector<host::Command> steps = host::commandsOf(c);
            for (size_t n = 0; n < steps.size() && n < kMostSteps; ++n) runs.push(commandId(steps[n]));
            j.set("macro", std::move(runs));
        }
        if (const std::string why = whyNotRun(c); !why.empty()) j.set("refused", why);
        else if (host::canRun(c) == false) j.set("now", false);
        list.push(std::move(j));
    }
    Json out = Json::object().set("total", (int64_t)all.size());
    out.set("next", first - 1 + max < (int64_t)all.size() ? Json(first + max) : Json());
    return out.set("commands", std::move(list));
}

} // namespace cunductor::requests
