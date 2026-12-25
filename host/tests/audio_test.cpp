// The core's audio service through this piece, on a made-up Cubase that refuses what the real one refuses.
#include "cunductor/audio_event.h"
#include "cunductor/context.h"
#include "cunductor/fake_cubase.h"
#include "cunductor/host.h"
#include "cunductor/project.h"
#include "cunductor/song_part.h"
#include "cunductor/song_track.h"
#include "cunductor/tempo.h"

#include <cmath>

#include "check.h"

using namespace cunductor::host;

namespace {

bool near(double a, double b) { return std::fabs(a - b) < 1e-4; }

struct Song {
    FakeCubase cubase;
    uint64_t vox = cubase.addTrack(FakeCubase::kAudio, "Vox"), keys = cubase.addTrack(FakeCubase::kMidi, "Keys");
    uint64_t verse = cubase.addAudio(vox, 4, 12, "Verse");

    // One edit: what the call came to; what was refused leaves nothing behind.
    template <class Do>
    Outcome edit(Do what)
    {
        CHECK(openEdit(0).ok);
        Outcome o = what();
        uint64_t row = 0;
        CHECK(closeEdit("Edit", row).ok == o.ok);
        return o;
    }
};

void reads()
{
    Song s;
    FakeCubase::Audio& a = *s.cubase.audio(s.verse);
    a.volume = -3, a.fadeIn = 0.5, a.pitch = -2, a.stretch = 0.5, a.clip = 8, a.bpm = 90, a.selected = a.musical = a.curve = true;
    const uint64_t part = s.cubase.addAudioPart(s.vox, 0, 4, "Takes");
    const auto all = eventsOf(s.vox);
    CHECK(audioMissing().empty() && all.size() == 2 && all[0].id == part && all[0].isPart && all[0].holds == 1 && all[0].name == "Takes" && eventsOf(s.keys).empty() && eventsOf(4711).empty());
    const AudioEvent& e = all[1];
    CHECK(e.track == s.vox && near(e.start, 4) && near(e.end, 12) && near(e.seconds(), 4) && e.volume == -3 && e.fadeIn == 0.5 && e.pitch == -2 && e.stretch == 0.5 && e.name == "Verse");
    CHECK(e.selected && e.musical && e.volumeCurve && !e.muted && !e.locked && selectedEvents() == std::vector<uint64_t>{ s.verse });
    const auto clip = clipOf(s.verse);
    CHECK(clip && clip->file == "D:/Audio/Verse.wav" && clip->seconds == 8 && clip->bpm == 90 && clip->musical && !clipOf(part));
    CHECK(eventsIn(part).size() == 1 && eventsIn(s.verse).empty() && near(*secondsAt(4), 2) && near(*placeAt(2), 4) && !secondsAt(-1));

    uint64_t found = 0;
    const std::string id = eventId(s.verse);
    CHECK(id.starts_with("a-") && findEvent(id, found) == Found::Yes && found == s.verse && findEvent("a-x", found) == Found::UnknownId);
    const Context c = readContext();
    CHECK(c.selectedEvents == 1 && c.events.size() == 1 && c.events[0].id == id && c.events[0].name == "Verse" && c.events[0].track == trackId(s.vox));
    ProjectReader reader({});
    CHECK(reader.turn() == Turn::Done && reader.result().tracks[0].audioEvents == 2 && reader.result().tracks[1].audioEvents == -1 && reader.result().tracks[0].parts == -1);
    s.cubase.track(s.vox)->audio.erase(s.verse);
    CHECK(findEvent(id, found) == Found::Gone && !readEvent(s.verse));
}

void edits()
{
    Song s;
    uint64_t left = 0, right = 0, copy = 0, there = 0;
    const uint64_t dub = s.cubase.addTrack(FakeCubase::kAudio, "Dub");
    CHECK(s.edit([&] { return cutEvent(s.verse, 8, left, right); }).ok && !readEvent(s.verse) && near(readEvent(left)->end, 8) && near(readEvent(right)->offset, 2) && s.cubase.rows.size() == 1);
    CHECK(s.edit([&] { return moveEvent(right, 4); }).ok && near(readEvent(right)->start, 12));
    CHECK(s.edit([&] { return copyEvent(right, s.vox, 20, copy); }).ok && near(readEvent(copy)->end, 24));
    CHECK(s.edit([&] { return eventToTrack(copy, dub, 0, there); }).ok && !readEvent(copy) && readEvent(there)->track == dub);
    CHECK(s.edit([&] { return changeEvent(left, { {}, 7.0, -6.0, 0.25, 0.5, 3.0, true, "Mine" }); }).ok);
    const AudioEvent e = *readEvent(left);
    CHECK(near(e.end, 7) && e.volume == -6 && e.fadeIn == 0.25 && e.fadeOut == 0.5 && e.pitch == 3 && e.muted && e.name == "Mine");
    CHECK(s.edit([&] { return stretchEvent(left, 2); }).ok && near(readEvent(left)->end, 10) && readEvent(left)->stretch == 2);
    CHECK(s.edit([&] { return deleteEvents({ left, right }); }).ok && eventsOf(s.vox).empty());
    s.cubase.undo();
    CHECK(eventsOf(s.vox).size() == 2);
}

void refusals()
{
    Song s;
    uint64_t a = 0, b = 0;
    const auto no = [&](auto what, const char* why) {
        const Outcome o = s.edit(what);
        return !o.ok && o.why.en() == why;
    };
    const char* const kRange = "a position or a value is outside what Cubase takes";
    CHECK(no([&] { return cutEvent(s.verse, 4, a, b); }, kRange) && no([&] { return cutEvent(s.verse, 13, a, b); }, kRange));
    CHECK(no([&] { return changeEvent(s.verse, { {}, 13.0 }); }, kRange) && no([&] { return changeEvent(s.verse, { 3.0 }); }, kRange));
    CHECK(no([&] { return changeEvent(s.verse, { {}, {}, 25.0 }); }, kRange) && no([&] { return changeEvent(s.verse, { {}, {}, {}, 3.0, 2.0 }); }, kRange) && no([&] { return changeEvent(s.verse, { {}, {}, {}, {}, {}, 25.0 }); }, kRange));
    CHECK(no([&] { return stretchEvent(s.verse, 11); }, kRange) && no([&] { return stretchEvent(s.verse, 0.05); }, kRange) && no([&] { return moveEvent(s.verse, -5); }, kRange) && no([&] { return moveEvent(s.verse, 1000); }, kRange));
    CHECK(no([&] { return copyEvent(s.verse, s.keys, 0, a); }, "this kind of track cannot take it"));
    const uint64_t second = s.cubase.addAudio(s.vox, 12, 20, "Two"), part = s.cubase.addAudioPart(s.vox, 40, 44, "Takes");
    CHECK(no([&] { return crossfade(s.verse, second, true); }, "the two do not overlap") && no([&] { return changeEvent(part, { {}, {}, -3.0 }); }, "this kind of track cannot take it"));
    CHECK(no([&] { return moveEvent(eventsIn(part)[0].id, 1); }, "it is in an audio part"));
    s.cubase.audio(second)->start = 10;
    CHECK(s.edit([&] { return crossfade(s.verse, second, true); }).ok && readEvent(s.verse)->crossedAfter == second && readEvent(second)->crossedBefore == s.verse && near(readEvent(second)->fadeIn, 1));
    CHECK(no([&] { return changeEvent(second, { {}, {}, {}, 0.5 }); }, "there is a crossfade") && no([&] { return cutEvent(s.verse, 11, a, b); }, "there is a crossfade"));
    CHECK(s.edit([&] { return moveEvent(second, 1); }).ok && near(readEvent(s.verse)->fadeOut, 0.5));
    CHECK(s.edit([&] { return moveEvent(second, 10); }).ok && !readEvent(s.verse)->crossedAfter && near(readEvent(s.verse)->fadeOut, 0.5));
    s.cubase.audio(s.verse)->musical = true;
    CHECK(no([&] { return changeEvent(s.verse, { {}, 10.0 }); }, "it is in Musical Mode") && no([&] { return stretchEvent(s.verse, 2); }, "it is in Musical Mode"));
    s.cubase.audio(s.verse)->locked = true;
    CHECK(no([&] { return moveEvent(s.verse, 1); }, "the track or the audio is locked or frozen in Cubase"));
    CHECK(!s.edit([&] {
        moveEvent(second, 1);
        return deleteEvents({ s.verse });       // a refusal takes the whole edit back
    }).ok && near(readEvent(second)->start, 21));
}

void kept()
{
    Song s;
    uint64_t left = 0, right = 0, again = 0;
    {
        const auto copy = KeptEvent::of(s.verse);
        CHECK(copy && s.edit([&] { return copy->writeAgain(s.vox, again); }).why == "it is in the project again");
        CHECK(s.edit([&] { return cutEvent(s.verse, 8, left, right); }).ok);
        CHECK(s.edit([&] {
            deleteEvents({ left, right });
            return copy->writeAgain(s.vox, again);
        }).ok && eventsOf(s.vox).size() == 1 && near(readEvent(again)->end, 12));
    }
    CHECK(s.cubase.keptAudio.empty());
    stop();
    s.cubase.noKeep = true;
    CHECK(start(table()).empty() && audioMissing().empty() && !KeptEvent::can() && !KeptEvent::of(again));
    stop();
    s.cubase.noAudio = true;
    CHECK(start(table()).empty() && audioMissing().starts_with("the Cubays core cannot") && eventsOf(s.vox).empty() && !readEvent(again) && selectedEvents().empty());
}

} // namespace

void audioTests()
{
    reads();
    edits();
    refusals();
    kept();
}
