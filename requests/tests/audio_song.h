// The song the tests of the audio.* steps work on, and what a task has to come to there and back.
#pragma once
#include <cmath>
#include <cstdio>

#include "cunductor/audio_event.h"
#include "song_world.h"

namespace cunductor::requests::audio_song {

using Fake = host::FakeCubase;

template <class... A>
void told(const char* form, A... with)
{
    if (!marksOnly) printf(form, with...);
}

inline std::string number(double v)
{
    char text[32];
    snprintf(text, sizeof text, "%.3g", v + 0.0);
    return text;
}

// "Vox" with a verse (bars 2 to 5) and a clap (bar 9); "Dub" is empty; the files go on behind the events.
struct Song : SongWorld {
    uint64_t vox, dub, keys, verse, clap;
    Song()
    {
        vox = cubase.addTrack(Fake::kAudio, "Vox");
        dub = cubase.addTrack(Fake::kAudio, "Dub");
        keys = cubase.addTrack(Fake::kMidi, "Keys");
        verse = cubase.addAudio(vox, 4, 20, "Verse");
        clap = cubase.addAudio(vox, 32, 36, "Clap");
        cubase.audio(verse)->clip = 12;
        cubase.audio(verse)->offset = 1;
    }
    std::string on(uint64_t t) const { return "'track':'" + host::trackId(t) + "'"; }
    static std::string id(uint64_t e) { return "'" + host::eventId(e) + "'"; }
    std::string of(uint64_t e) const { return "'event':" + id(e); }

    // All that lies on a track, from the left: "name start-end offset", a * at a name of its own, and what is not as usual.
    std::string on(const char* name)
    {
        std::string all;
        std::vector<const Fake::Audio*> there;              // by their own ids: what came back has another one there
        for (const auto& [id, a] : cubase.track(name)->audio) there.push_back(&a);
        std::stable_sort(there.begin(), there.end(), [](const Fake::Audio* a, const Fake::Audio* b) { return a->start < b->start; });
        const std::vector<host::AudioEvent> events = host::eventsOf(cubase.track(name)->handle);
        for (size_t i = 0; i < events.size(); ++i) {
            const host::AudioEvent& e = events[i];
            const Fake::Audio& a = *there[i];
            all += (all.empty() ? "" : " | ") + e.name + (a.name.empty() || a.part ? " " : "* ") + number(a.start) + '-' + number(a.end);
            if (std::fabs(a.offset) > 1e-4) all += " o" + number(a.offset);
            if (a.volume) all += " v" + number(a.volume);
            if (a.fadeIn) all += " in" + number(a.fadeIn);
            if (a.fadeOut) all += " out" + number(a.fadeOut);
            if (a.pitch) all += " p" + number(a.pitch);
            if (std::fabs(a.stretch - 1) > 1e-6) all += " s" + number(a.stretch);
            if (a.after) all += " x";
            if (a.muted) all += " m";
            if (a.part) all += " part" + std::to_string(a.inside.size());
        }
        return all;
    }

    // It comes to `then`, in one row, and both ways of taking it back bring what was there before.
    void goes(const std::string& steps, const std::string& then)
    {
        const std::string was = on("Vox") + " / " + on("Dub");
        run(steps);
        const std::string now = on("Vox") + " / " + on("Dub");
        CHECK(now == then && w.windowState() == TaskState::Done && cubase.rows.size() == 1);
        if (now != then || w.windowState() != TaskState::Done) told("  %s\n  is %s\n  %s\n", steps.c_str(), now.c_str(), result().dump().c_str());
        later();
        CHECK(w.windowState() == TaskState::Done);
        cubase.undo();
        later();
        CHECK(on("Vox") + " / " + on("Dub") == was && w.windowState() == TaskState::PutBack);
        if (w.windowState() != TaskState::PutBack) told("  %s\n  undone: %s\n", steps.c_str(), result().dump().c_str());
        cubase.redo();
        later();
        CHECK(w.windowState() == TaskState::Done);
        his();
        putBack();
        const std::string back = on("Vox") + " / " + on("Dub");
        CHECK(back == was && w.windowState() == TaskState::PutBack && cubase.rows.size() == 3);
        if (back != was || w.windowState() != TaskState::PutBack) told("  %s\n  back is %s\n  %s\n", steps.c_str(), back.c_str(), result().dump().c_str());
        w.finish();
        cubase.rows.clear(), cubase.undone.clear();
    }
    bool says(const std::string& steps, const std::string& reason, const std::string& part)
    {
        const std::string why = refused(steps);
        const bool good = why.starts_with(reason + ": ") && why.find(part) != std::string::npos;
        if (!good) told("  %s\n  %s\n", steps.c_str(), why.c_str());
        return good;
    }
};

} // namespace cunductor::requests::audio_song
