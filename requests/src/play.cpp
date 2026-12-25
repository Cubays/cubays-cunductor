// "play": plays, stops, sets cursor, locators and cycle, or tells where the cursor is. None of it changes the project, so
// nobody has to confirm it.
//   args {"action":"play"|"stop"|"status","from_bar":9,"to_bar":16,"cycle":true}       to_bar: the last bar included
//   "from":[9,3] and "to":[17,1] instead of the bars: places
//   args {"action":"set","cursor":[17,1],"locators":[[17,1],[25,1]],"cycle":true}
#include <windows.h>

#include <cmath>
#include <memory>

#include "cunductor/host.h"
#include "cunductor/song.h"
#include "list.h"
#include "playback.h"
#include "steps/names.h"

namespace cunductor::requests {
namespace {

std::unique_ptr<Playback> g_playback;

Json place(double ppq, host::Bars& bars)
{
    const std::optional<host::Bar> bar = bars.around(ppq);
    if (!bar) return Json();
    return Json::array().push((int64_t)bar->number).push(std::round(bar->beatAt(ppq) * 100) / 100);
}

void places(Json& out, const host::Transport& t)
{
    host::Bars bars;
    out.set("cycle", t.cycle);
    if (Json at = place(t.ppq, bars); !at.isNull()) {
        out.set("cursor", std::move(at));
        out.set("locators", Json::array().push(place(t.left, bars)).push(place(t.right, bars)));
    }
}

// did: what came of it, as one word.
Reply told(const char* did, const std::string& why = {})
{
    Json out = Json::object().set("did", did);
    if (!why.empty()) out.set("why", why);
    if (const std::optional<host::Transport> now = host::readTransport()) {
        out.set("playing", now->playing).set("recording", now->recording);
        places(out, *now);
    }
    return Reply::good(std::move(out));
}

// [bar, beat] inside the project. "" = `out` is that place, else why it is none.
std::string placeOf(const Json& at, const std::string& name, host::Bars& bars, double& out)
{
    const std::optional<host::Song> song = host::readSong();
    if (!song) return "the bars cannot be read here";
    if (!at.isArray() || at.items().size() != 2) return '"' + name + "\" is [bar, beat]";
    if (const std::string why = readPlace(at.items()[0], at.items()[1], bars, out); !why.empty()) return '"' + name + "\": " + why;
    return out < 0 || out > song->length + host::kSamePlace ? '"' + name + "\" lies outside the project" : std::string();
}

// The place "<name>" gives, else where "<name>_bar" begins or ends. "" = `out` has it, or neither is there.
std::string edge(const Json& args, const std::string& name, bool end, host::Bars& bars, std::optional<double>& out)
{
    const Json &at = args[name], &bar = args[name + "_bar"];
    if (!at.isNull() && !bar.isNull()) return "give \"" + name + "\" or \"" + name + "_bar\", not both";
    double found = 0;
    if (!at.isNull()) {
        if (std::string why = placeOf(at, name, bars, found); !why.empty()) return why;
    } else if (!bar.isNull()) {
        BarRange range;
        if (std::string why = readBars(bar, Json(), bars, range); !why.empty()) return why;
        found = end ? range.end : range.start;
    } else
        return "";
    out = found;
    return "";
}

// "" = `out` is what was asked for, else why it is none.
std::string read(const Json& args, Play& out)
{
    out.cycle = args["cycle"].boolOr(false);
    host::Bars bars;
    if (std::string why = edge(args, "from", false, bars, out.from); !why.empty()) return why;
    if (std::string why = edge(args, "to", true, bars, out.to); !why.empty()) return why;
    if (!out.from) return !out.to && !out.cycle ? "" : "a range needs \"from\" or \"from_bar\" as well";
    if (out.cycle && !out.to) return "a cycle needs \"to\" or \"to_bar\"";
    if (out.to && *out.to < *out.from + host::kSamePlace)
        return args["to"].isNull() && args["from"].isNull() ? "\"to_bar\" is before \"from_bar\"" : "the end is not after the beginning";
    return "";
}

std::string readSetting(const Json& args, Setting& out)
{
    for (const char* key : { "from_bar", "to_bar", "from", "to" })
        if (!args[key].isNull()) return "\"set\" does not take \"" + std::string(key) + "\": it takes \"cursor\", \"locators\" and \"cycle\"";
    host::Bars bars;
    double at = 0;
    if (const Json& cursor = args["cursor"]; !cursor.isNull()) {
        if (std::string why = placeOf(cursor, "cursor", bars, at); !why.empty()) return why;
        out.cursor = at;
    }
    if (const Json& locators = args["locators"]; !locators.isNull()) {
        if (!locators.isArray() || locators.items().size() != 2) return "\"locators\" is [[bar, beat], [bar, beat]]";
        for (const bool right : { false, true }) {
            if (std::string why = placeOf(locators.items()[right], "locators", bars, at); !why.empty()) return why;
            (right ? out.right : out.left) = at;
        }
    }
    if (args["cycle"].isBool()) out.cycle = args["cycle"].boolOr(false);
    return out.cursor || out.left || out.cycle ? "" : "\"set\" needs \"cursor\", \"locators\" or \"cycle\"";
}

} // namespace

Playback& playback()
{
    if (!g_playback)
        usePlayback({ [](int ms) { host::watchLater(ms, [] { if (g_playback) g_playback->tick(); }); }, [] { return (int64_t)GetTickCount64(); } });
    return *g_playback;
}

void usePlayback(Playback::Outside outside) { g_playback = std::make_unique<Playback>(std::move(outside)); }
void dropPlayback() { g_playback.reset(); }

Work play(const Request& r)
{
    const std::string action = r.args["action"].str();
    if (!host::songMissing().empty()) return inOneTurn(told("unavailable", host::songMissing()));
    if (action == "status") return inOneTurn(told("status"));
    if (action != "play" && action != "stop" && action != "set") return inOneTurn(Reply::refused(code::badRequest));
    if (action == "set") {
        Setting setting;
        if (const std::string why = readSetting(r.args, setting); !why.empty()) return inOneTurn(told("bad_range", why));
        return [setting, before = host::Transport{}, begun = false]() mutable -> std::optional<Reply> {
            Playback& p = playback();
            if (!begun) {
                if (const std::string no = p.set(setting, before); !no.empty()) return told(no.c_str());
                begun = true;
            } else
                p.tick();
            if (!p.settled()) return std::nullopt;
            const char* did = p.failed().empty() ? "set" : p.failed().c_str();
            Reply reply = told(did);
            Json was = Json::object();
            places(was, before);
            reply.result.set("before", std::move(was));
            host::log(std::string("play: ") + did);
            return reply;
        };
    }
    Play what;
    if (action == "play")
        if (const std::string why = read(r.args, what); !why.empty()) return inOneTurn(told("bad_range", why));

    return [what, stop = action == "stop", begun = false, before = false]() mutable -> std::optional<Reply> {
        Playback& p = playback();
        if (!begun) {
            if (const std::string no = stop ? p.stop() : p.play(what); !no.empty()) return told(no.c_str());
            begun = true;
            before = p.wasPlaying();
        } else
            p.tick();
        if (!p.settled()) return std::nullopt;
        const char* did = !p.failed().empty() ? p.failed().c_str() : stop ? (before ? "stopped" : "not_playing") : what.cycle ? "cycle" : what.to ? "range" : "playing";
        Reply reply = told(did);
        if (!stop && before) reply.result.set("was_playing", true);
        host::log(std::string("play: ") + did);
        return reply;
    };
}

} // namespace cunductor::requests
