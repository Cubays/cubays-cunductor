// {"kind":"audio.change","event":"a-..","start":[9,1],"end":[13,1],"volume_by":"-3 dB","fade_out":2,"pitch":-12,"mute":false,"name":"Verse"}:
// at least one of them
#include <charconv>
#include <cmath>
#include <cstdio>

#include "cunductor/texts.h"
#include "event_plan.h"
#include "event_step.h"
#include "event_tempo.h"
#include "names.h"
#include "song_clock.h"

namespace cunductor::requests {
namespace {

constexpr double kLoudest = 24, kQuietest = -120, kMostPitch = 24;

} // namespace

std::optional<double> decibels(const Json& given)
{
    if (given.isNumber()) return given.numberOr(0);
    std::string text = given.str();
    if (text.ends_with("dB")) text.resize(text.size() - 2);
    while (!text.empty() && text.back() == ' ') text.pop_back();
    if (text == "-oo") return host::kSilence;
    const char* const from = text.c_str() + (text.starts_with('+') ? 1 : 0);
    double v = 0;
    const auto [end, bad] = std::from_chars(from, text.c_str() + text.size(), v);
    return bad == std::errc() && end == text.c_str() + text.size() && std::isfinite(v) ? std::optional(v) : std::nullopt;
}

namespace {

// A fade so many beats long, from the start or up to the end of the event; < 0 = it does not fit.
double fadeSeconds(const host::AudioEvent& e, double beats, bool in, TaskDraft& draft)
{
    const std::optional<host::Bar> bar = draft.bars.around(in ? e.start : e.end - 2 * host::kSamePlace);
    if (!bar || !(beats >= 0) || !std::isfinite(beats)) return -1;
    const double length = beats * 4 / bar->unit;
    const std::optional<double> at = secondsAt(in ? e.start + length : e.end - length, draft);
    return !at ? -1 : in ? *at - e.startSeconds : e.endSeconds - *at;
}

const char kCrossed[] = " end of it is crossfaded with another event, and there the fade is as long as the overlap. Move or trim one of the two, or take the crossfade off first with audio.crossfade and \"on\": false.";

} // namespace

MadeStep audioChange(const Json& args, TaskDraft& draft)
{
    if (const std::string why = host::audioMissing(); !why.empty() || !draft.song()) return noStep("unavailable", "Audio events cannot be changed here: " + why + '.');
    const Meant event = eventMeant(args["event"].str(), draft);
    if (!event.thing) return noStep(event.reason, event.why);
    const ThingRef& e = event.thing;
    if (const std::string why = whyNot(*e); !why.empty()) return noStep("locked", why);
    const auto has = [&](const char* key) { return !args[key].isNull(); };
    const bool sound = has("volume") || has("volume_by") || has("fade_in") || has("fade_out") || has("pitch") || has("transpose");
    if (!sound && !has("start") && !has("end") && !has("mute") && !has("name"))
        return noStep("bad_step", "It needs something to change: \"start\", \"end\", \"volume\", \"volume_by\", \"fade_in\", \"fade_out\", \"pitch\", \"transpose\", \"mute\" or \"name\".");
    if ((has("volume") && has("volume_by")) || (has("pitch") && has("transpose"))) return noStep("bad_step", "\"volume\" and \"volume_by\" exclude each other, and so do \"pitch\" and \"transpose\".");

    Audio::State next = e->audio->last();
    const host::AudioEvent was = next.is;
    host::AudioEvent& is = next.is;
    const std::optional<host::AudioEvent> far = elsewhere(next, draft);
    bool rests = false;
    if (was.isPart && sound)
        return noStep("wrong_kind", "This is an audio part. It takes \"start\", \"end\", \"mute\" and \"name\" and has no volume, fades or pitch of its own. "
                                    "The user can turn it into audio events with Audio > Dissolve Part.");

    if (has("start") || has("end")) {
        double start = was.start, end = was.end;
        for (const auto& [key, to] : { std::pair{ "start", &start }, std::pair{ "end", &end } }) {
            if (!has(key)) continue;
            const std::vector<Json>& at = args[key].items();
            const std::string why = at.size() == 2 ? readPlace(at[0], at[1], draft.bars, *to) : std::string("\"") + key + "\" is [bar, beat]";
            if (!why.empty()) return noStep(at.size() == 2 ? "out_of_range" : "bad_step", why + '.');
        }
        if (std::fabs(start - was.start) >= host::kSamePlace || std::fabs(end - was.end) >= host::kSamePlace) {
            if (was.musical)
                return noStep("musical_mode", "Its file is in Musical Mode, and Cubase does not let such an event be trimmed from here. To make it shorter cut it with audio.cut and delete the rest with audio.delete; "
                                              "to repeat it take audio.copy. For the rest Musical Mode has to be off first. It is switched off with {\"kind\":\"audio_clip.set\",\"event\":...,\"musical_mode\":false}, for every audio event of that file; the user finds the switch as Follow Tempo in the Info Line and the Sample Editor.");
            if (const std::string why = trimTo(*e->audio, next, start, end, draft); !why.empty()) return noStep("out_of_range", why);
            rests = far.has_value();
        }
    }
    if (has("volume") || has("volume_by")) {
        const bool by = has("volume_by");
        const std::optional<double> v = decibels(args[by ? "volume_by" : "volume"]);
        if (!v || (by && *v <= host::kSilence)) return noStep("bad_step", by ? "\"volume_by\" is for example \"-3 dB\" or \"+2 dB\"." : "\"volume\" is for example \"-3 dB\", or \"-oo\" for silence.");
        if (!by || is.volume > host::kSilence) is.volume = by ? is.volume + *v : *v;
        if (is.volume != host::kSilence && (is.volume < kQuietest || is.volume > kLoudest)) {
            char text[120];
            snprintf(text, sizeof text, "An audio event takes -120 dB to +24 dB, or \"-oo\". It is at %.2f dB now.", was.volume);
            return noStep("out_of_range", text);
        }
    }
    for (const bool in : { true, false }) {
        const char* const key = in ? "fade_in" : "fade_out";
        if (!has(key)) continue;
        if ((in ? next.before : next.after).lock()) return noStep("crossfade", std::string(in ? "The left" : "The right") + kCrossed);
        const double length = args[key].isNumber() ? fadeSeconds(is, args[key].numberOr(-1), in, draft) : -1;
        if (length < 0) return noStep("out_of_range", '"' + std::string(key) + "\" is a length in beats, 0 for none, and not longer than the event.");
        rests |= far && std::fabs(fadeSeconds(*far, args[key].numberOr(-1), in, draft) - length) > 1e-4;
        (in ? is.fadeIn : is.fadeOut) = length;
    }
    if (has("fade_in") || has("fade_out"))
        if (const std::string why = fadesFit(next); !why.empty()) return noStep("out_of_range", why);
    if (has("pitch") || has("transpose")) {
        const Json& v = args[has("pitch") ? "pitch" : "transpose"];
        if (!v.isNumber()) return noStep("bad_step", "\"pitch\" and \"transpose\" are numbers of semitones.");
        is.pitch = v.numberOr(0) + (has("pitch") ? 0 : was.pitch);
        if (!(std::fabs(is.pitch) <= kMostPitch)) {
            char text[120];
            snprintf(text, sizeof text, "The pitch of an audio event goes from -24 to +24 semitones. It is at %.4g now.", was.pitch);
            return noStep("out_of_range", text);
        }
    }
    if (has("mute")) {
        if (!args["mute"].isBool()) return noStep("bad_step", "\"mute\" is true or false.");
        is.muted = args["mute"].boolOr(false);
    }
    if (has("name")) {
        is.ownName = was.isPart || !args["name"].str().empty();
        if (is.ownName) is.name = cleanName(args["name"]);
        else if (was.ownName) is.name = e->audio->clip.name;
        if (is.ownName && is.name.empty()) return noStep("bad_name", "The \"name\" of an audio event has 1 to " + std::to_string(kMaxName) + " characters, or \"\" for the name of its file; an audio part needs one.");
    }

    unsigned fields = 0;
    if (std::fabs(is.start - was.start) >= host::kSamePlace || std::fabs(is.end - was.end) >= host::kSamePlace) fields |= kLength;
    if (is.volume != was.volume) fields |= kVolume;
    if (has("fade_in") && std::fabs(is.fadeIn - was.fadeIn) >= 1e-3) fields |= kFadeIn;
    if (has("fade_out") && std::fabs(is.fadeOut - was.fadeOut) >= 1e-3) fields |= kFadeOut;
    if (is.pitch != was.pitch) fields |= kPitch;
    if (is.muted != was.muted) fields |= kMute;
    if (is.name != was.name) fields |= kName;
    if (!fields) return noStep("no_change", "The audio is like that already.");
    Audio::State& left = nextState(e, draft);
    left.is = is, left.linearAt = next.linearAt;
    if (fields & kLength) followCrossfades(e, draft);
    edit::Description d;
    d.title = say("Change audio {0} on {1}", e->label, next.track->label);
    return eventStep(e, fields, std::move(d), draft, rests);
}

} // namespace cunductor::requests
