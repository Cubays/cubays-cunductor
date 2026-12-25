// {"kind":"track.colour","track":"t-..","colour":"#4060C0"}: the nearest colour of the project's palette, one of its names, or "default"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "cunductor/texts.h"
#include "cunductor/clean_text.h"
#include "cunductor/color.h"
#include "cunductor/counted.h"
#include "cunductor/song_track.h"
#include "list.h"
#include "old_and_new.h"

namespace cunductor::requests {
namespace {

constexpr size_t kMostNames = 60;

std::string lower(std::string s)
{
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

int apart(uint32_t a, uint32_t b)
{
    int sum = 0;
    for (int shift : { 0, 8, 16 }) {
        const int d = (int)(a >> shift & 255) - (int)(b >> shift & 255);
        sum += d * d;
    }
    return sum;
}

// With its value: the names of a palette are mostly numbers.
Words named(const host::Color& c)
{
    if (c.slot < 0) return c.name;
    char hex[8];
    snprintf(hex, sizeof hex, "#%06X", (unsigned)(c.rgb & 0xFFFFFF));
    return say(texts::kPair, c.name, Words(hex));
}

} // namespace

MadeStep trackColour(const Json& args, TaskDraft& draft)
{
    if (!draft.song()) return noStep("unavailable", "Tracks cannot be coloured here: " + host::arrangeMissing() + '.');
    const Meant track = trackMeant(args["track"].str(), draft);
    if (!track.thing) return noStep(track.reason, track.why);
    const ThingRef& t = track.thing;
    const std::vector<host::Color> colors = host::palette();
    if (colors.empty()) return noStep("unavailable", "The colours of this project cannot be read.");

    const std::string wanted = lower(args["colour"].str());
    host::Color to;
    Words note;
    if (wanted == "default") {
        to.name = say("default colour");
    } else if (wanted.size() == 7 && wanted[0] == '#' && wanted.find_first_not_of("0123456789abcdef", 1) == std::string::npos) {
        const uint32_t rgb = (uint32_t)std::strtoul(wanted.c_str() + 1, nullptr, 16);
        to = *std::min_element(colors.begin(), colors.end(), [&](const host::Color& a, const host::Color& b) { return apart(a.rgb, rgb) < apart(b.rgb, rgb); });
        if (to.rgb != rgb) note = say("The nearest one in the palette");
    } else {
        const auto named = std::find_if(colors.begin(), colors.end(), [&](const host::Color& c) { return lower(c.name) == wanted; });
        if (named == colors.end()) {
            std::string all;
            for (size_t i = 0; i < std::min(colors.size(), kMostNames); ++i) all += (i ? ", " : "") + panel::cleanText(colors[i].name.en(), 40);
            return noStep("no_such_colour", "\"colour\" is \"#RRGGBB\", \"default\" or a name of the project's palette: " + all + '.');
        }
        to = *named;
    }
    const std::optional<host::TrackColor> old = t->made ? host::TrackColor{} : host::colorOf(t->handle);
    if (!old) return noStep("unavailable", "The colour of this track cannot be read.");
    if (!draft.claim("colour of " + keyOf(t))) return noStep("twice", "An earlier step of this task colours this track already.");
    if (!t->made && !old->mixed && old->slot == to.slot) return noStep("no_change", "The track has that colour already.");

    OldAndNew v;
    v.thing = t;
    v.shown.looks = true;
    v.shown.noun = say("colour");
    v.shown.target = { t->label };
    v.shown.title = say("Colour track {0}", t->label);
    v.shown.old.text = t->made ? say("as Cubase makes it") : named(*old);
    v.shown.wanted.text = named(to);
    v.shown.note = note;
    if (t->made) v.shown.needs = { t->step };
    v.comesBack = !old->mixed;
    v.other = say("the track was given another colour");
    v.shows = [t] {
        const std::optional<host::TrackColor> now = host::colorOf(t->handle);
        return !now ? Words() : now->mixed ? say("several colours") : named(*now);
    };
    v.set = [t, to = to.slot, back = old->slot](bool there) { return host::colorTrack(t->handle, there ? to : back); };
    v.now = [t, to = to.slot, back = old->slot, mixed = old->mixed] {
        const std::optional<host::TrackColor> now = host::colorOf(t->handle);
        if (!now) return OldAndNew::Now::Gone;
        if (now->mixed) return mixed ? OldAndNew::Now::Old : OldAndNew::Now::Other;
        return now->slot == to ? OldAndNew::Now::New : (now->slot == back && !mixed) || t->made ? OldAndNew::Now::Old : OldAndNew::Now::Other;
    };
    draft.touches(t);
    return { oldAndNew(std::move(v), draft.edit()), {}, {}, {}, {}, {}, {} };
}

} // namespace cunductor::requests
