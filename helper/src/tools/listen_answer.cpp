#include "listen_answer.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "../measured.h"
#include "../sound_block.h"

namespace cunductor::helper {
namespace {

std::string levelText(const measure::Matched& m)
{
    if (!m.reason.empty()) return "The two were not compared: " + m.reason + '.';
    if (std::fabs(m.differenceLu) < 0.05) return "It is as loud as the earlier one.";
    char text[80];
    snprintf(text, sizeof text, "It is %.1f LU %s than the earlier one.", std::fabs(m.differenceLu), m.differenceLu > 0 ? "louder" : "softer");
    return text;
}

// What the client would otherwise overlook among the numbers.
std::string besidesText(const Json& r, const Json& numbers)
{
    std::string s;
    if (r["stopped_playing"].boolOr(false)) s += "Cubase was playing and has stopped for it: tell the user. ";
    if (r["tracks"].items().size() > 1) s += "\"measured\" is all of them together, \"tracks\" has each by itself. ";
    std::string not_heard;
    for (const Json& t : r["tracks"].items())
        if (t.has("silent_because")) not_heard += (not_heard.empty() ? "" : ", ") + t["name"].str() + " (" + t["silent_because"].str() + ")";
    if (!not_heard.empty()) s += "Silent in Cubase now: " + not_heard + ". ";
    std::string off;
    for (const Json& t : r["tracks"].items())
        if (const int64_t o = t["octaves_above_notes"].intOr(0))
            off += (off.empty() ? "" : ", ") + t["name"].str() + " sounds " + std::to_string(std::abs(o)) + (std::abs(o) == 1 ? " octave " : " octaves ") + (o > 0 ? "higher" : "lower");
    if (!off.empty()) s += "Against its written notes " + off + ". ";
    if (clips(numbers["peak_db"].numberOr(-1)))      // the plain sum is nowhere in Cubase, so nothing clips there
        s += r["tracks"].items().size() > 1 ? "Together they peak at 0 dB or above: that is their plain sum, not the mix. " : std::string(kClips) + ' ';
    return s;
}

} // namespace

std::string listenText(const Json& r)
{
    const std::string& did = r["did"].str();
    const std::string& why = r["why"].str();
    if (did == "unavailable") return "Cubase cannot render from here" + (why.empty() ? std::string(".") : ": " + why + '.');
    if (did == "recording") return "Cubase is recording, so nothing was rendered.";
    if (did == "busy") return "Cubase is busy, so nothing was rendered" + (why.empty() ? std::string(".") : ": " + why + '.') + " Try again in a moment.";
    if (did == "bad_range" || did == "no_sound") return "Nothing was rendered: " + why + '.';
    if (did == "forgotten") return "There is no such listening any more. Ask for the bars again.";
    if (did == "rendering") return "Cubase is still rendering. Call this tool again with \"listening\": \"" + r["listening"].str() + "\" and the same \"sound\" and \"against\"; it waits for the end.";
    return "Cubase did not render it" + (why.empty() ? std::string(".") : ": " + why + '.');
}

ToolResult listened(Json answer, const Sound& now, const Wanted& wanted)
{
    ToolResult out;
    std::string say;
    const Json numbers = measured(now, answer["bars"]);
    const measure::View view = viewOf(now);
    measure::Matched matched;
    if (wanted.earlier) {
        matched = measure::matchLoudness(viewOf(*wanted.earlier), view);
        say += levelText(matched) + ' ';
    }
    say += besidesText(answer, numbers);
    const bool silent = numbers["silent"].boolOr(false);
    if (silent) {
        say += "These bars are silent, so there is nothing to hear.";
    } else if (!wanted.sound) {
        say += "You have not heard anything: these are measurements.";
    } else {
        say += "The sound comes with this answer as audio. If no audio has reached you, only text or the path of a file, then you have not heard it: say so, and go by the measurements. "
               "Tell the user apart what you hear and what is measured.";
        out.more = Json::array();
        const std::string cut = "first " + std::to_string((int)kMostSeconds) + " seconds only";
        const auto add = [&](std::string label, const measure::View& v) {
            if ((double)v.frames / v.sampleRate > kMostSeconds) label += " (" + cut + ')';
            out.more.push(textBlock(label + ':')).push(soundBlock(v));
        };
        if (!wanted.earlier) {
            add("The bars", view);
        } else if (matched.reason.empty()) {
            say += " Both are given equally loud. Not hearing a difference does not mean that there is none.";
            measure::View a = viewOf(*wanted.earlier), b = view;
            a.samples = matched.a.data();
            b.samples = matched.b.data();
            add("A, the earlier one", a);
            add("B, the bars now", b);
        } else {
            add("A, the earlier one", viewOf(*wanted.earlier));
            add("B, the bars now", view);
        }
    }
    answer.set("message", std::move(say)).set("sound", wanted.sound && !silent).set("measured", numbers);
    if (wanted.earlier) answer.set("against", Json::object().set(wanted.against.starts_with("listen-") ? "listen_id" : "file", wanted.against).set("measured", measured(*wanted.earlier, {}))).set("difference", difference(*wanted.earlier, now, matched));
    out.data = Json::object();
    for (const Json::Member& m : answer.members())
        if (m.first != "bars" && m.first != "file" && m.first != "sum_file") out.data.set(m.first, m.second);
    return out;
}

} // namespace cunductor::helper
