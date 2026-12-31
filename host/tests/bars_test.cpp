// Cutting, glueing and repeating, and bars of the whole song, through this piece on the made-up Cubase.
#include "cunductor/bars.h"

#include <cmath>

#include "check.h"
#include "cunductor/audio_event.h"
#include "cunductor/fake_cubase.h"
#include "cunductor/host.h"
#include "cunductor/song_part.h"
#include "cunductor/unseen.h"

using namespace cunductor::host;

namespace {

bool near(double a, double b) { return std::fabs(a - b) < 1e-4; }

struct Song {
    FakeCubase cubase;
    uint64_t keys = cubase.addTrack(FakeCubase::kMidi, "Keys"), vox = cubase.addTrack(FakeCubase::kAudio, "Vox");
    uint64_t verse = cubase.addPart(keys, 0, 16, "Verse"), chorus = cubase.addPart(keys, 16, 32, "Chorus");
    uint64_t take = cubase.addAudio(vox, 8, 24, "Take");
    Song() { cubase.addNote(verse, { 6, 4, 60, 100, 0 }); }

    template <class Do>
    Outcome edit(Do what)
    {
        CHECK(openEdit(0).ok);
        Outcome o = what();
        uint64_t row = 0;
        CHECK(o.ok ? closeEdit("Edit", row).ok : dropEdit());
        return o;
    }
    std::string on(uint64_t track)
    {
        std::string all;
        for (uint64_t id : partsOf(track)) all += readPart(id)->name + ' ' + std::to_string(std::lround(readPart(id)->start)) + '-' + std::to_string(std::lround(readPart(id)->end)) + ' ';
        for (const AudioEvent& e : eventsOf(track)) all += e.name + ' ' + std::to_string(std::lround(e.start)) + '-' + std::to_string(std::lround(e.end)) + (e.isPart ? "p " : " ");
        return all;
    }
};

std::vector<uint64_t> sharedWith(uint64_t part)
{
    SharedParts all;
    while (all.next()) {}
    return all.of(part);
}

void pieces()
{
    Song s;
    uint64_t left = 0, right = 0, whole = 0, copy = 0;
    CHECK(s.edit([&] { return cutPart(s.verse, 8, left, right); }).ok && s.on(s.keys) == "Verse 0-8 Verse 8-16 Chorus 16-32 " && !readPart(s.verse));
    CHECK(notesOf(left).size() == 1 && notesOf(right).size() == 1);         // the note across it
    CHECK(s.edit([&] { return glueParts({ right, left }, whole); }).ok && s.on(s.keys) == "Verse 0-16 Chorus 16-32 " && notesOf(whole).size() == 2);
    s.cubase.undo(), s.cubase.undo();
    CHECK(readPart(s.verse) && !readPart(left) && notesOf(s.verse).size() == 1);            // by the number it had
    CHECK(s.edit([&] { return sharePart(s.verse, s.keys, 40, copy); }).ok && near(readPart(copy)->start, 40) && copiesOf(copy).places == 2 && copiesOf(s.verse).shared == Answer::Yes);
    CHECK(sharedWith(s.verse) == std::vector<uint64_t>{ copy } && sharedWith(copy) == std::vector<uint64_t>{ s.verse } && sharedWith(s.chorus).empty());
    CHECK(s.edit([&] { return copyPart(s.verse, s.keys, 60, copy); }).ok && copiesOf(copy).shared == Answer::No);
    CHECK(!s.edit([&] { return cutPart(s.verse, 16, left, right); }).ok && !s.edit([&] { return glueParts({ s.verse }, whole); }).ok && !s.edit([&] { return sharePart(4711, s.keys, 40, copy); }).ok);

    CHECK(s.edit([&] { return cutEvent(s.take, 16, left, right); }).ok && s.edit([&] { return glueEvents({ left, right }, whole); }).ok && s.on(s.vox) == "Take 8-24 " && !readEvent(whole)->isPart);
    const uint64_t clap = s.cubase.addAudio(s.vox, 32, 36, "Clap");
    CHECK(s.edit([&] { return glueEvents({ clap, whole }, copy); }).ok && s.on(s.vox) == "Take 8-36p " && readEvent(copy)->holds == 2);
    CHECK(s.edit([&] { return shareEvent(copy, 40, whole); }).ok && s.on(s.vox) == "Take 8-36p Take 40-68p ");
    CHECK(s.edit([&] { return glueEvents({ copy, s.verse }, whole); }).why == "it is not in the project any more");

    stop();
    s.cubase.oldArrange = true;
    CHECK(start(table()).empty());
    for (const Outcome& o : { s.edit([&] { return cutPart(s.verse, 8, left, right); }), s.edit([&] { return glueParts({ s.verse, s.chorus }, whole); }), s.edit([&] { return sharePart(s.verse, s.keys, 40, copy); }) })
        CHECK(o.why == "this Cubays core is older than Cunductor and cannot do that");
}

void bars()
{
    Song s;
    CHECK(barsMissing().empty());
    CHECK(s.edit([&] { return insertTime(16, 8, {}); }).ok && s.on(s.keys) == "Verse 0-16 Chorus 24-40 " && s.on(s.vox) == "Take 8-16 Take 24-32 ");
    s.cubase.undo();
    CHECK(s.edit([&] { return insertTime(16, 8, { s.keys }); }).ok && s.on(s.keys) == "Verse 0-16 Chorus 24-40 " && s.on(s.vox) == "Take 8-24 ");
    s.cubase.undo();
    CHECK(s.edit([&] { return removeTime(8, 16, {}); }).ok && s.on(s.keys) == "Verse 0-8 Chorus 8-24 " && s.on(s.vox) == "Take 8-16 ");
    s.cubase.undo();
    CHECK(s.edit([&] { return copyTime(0, 16, 32, true, {}); }).ok && s.on(s.keys) == "Verse 0-16 Chorus 16-32 Verse 32-48 " && s.on(s.vox) == "Take 8-24 Take 40-48 ");
    s.cubase.undo();
    CHECK(s.edit([&] { return copyTime(0, 16, 16, false, {}); }).ok && s.on(s.keys) == "Verse 0-16 Verse 16-32 Chorus 32-48 ");
    s.cubase.undo();
    s.cubase.track(s.keys)->locked = true;
    CHECK(s.edit([&] { return insertTime(16, 8, {}); }).ok && s.on(s.keys) == "Verse 0-16 Chorus 16-32 ");
    s.cubase.undo();
    CHECK(s.edit([&] { return insertTime(16, 8, { s.vox, s.keys }); }).why == "the track \"Keys\" is locked or frozen in Cubase");
    CHECK(s.edit([&] { return removeTime(8, 4000, {}); }).why == "a time signature would no longer be at the start of a bar");
    stop();
    s.cubase.noTime = true;
    CHECK(start(table()).empty() && barsMissing() == "the Cubays core cannot put bars in or take them out here");
}

} // namespace

void barsTests()
{
    pieces();
    bars();
}
