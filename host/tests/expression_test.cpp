// The core's expression service through this piece.
#include "cunductor/expression.h"

#include <cmath>

#include "check.h"
#include "cunductor/fake_cubase.h"
#include "cunductor/kept_part.h"
#include "cunductor/song_part.h"
#include "cunductor/texts.h"
#include "cunductor/unseen.h"

using namespace cunductor::host;

namespace {

struct Song {
    FakeCubase cubase;
    uint64_t strings = cubase.addTrack(FakeCubase::kInstrument, "Strings");
    uint64_t first = cubase.addPart(strings, 0, 16, "A"), second = cubase.addPart(strings, 16, 32, "B");
    uint64_t note = cubase.addNote(second, { 16, 2, 60, 90, 0 });
    Song()
    {
        cubase.maps = { { "Strings", { { "Staccato", "", 0 }, { "Tenuto", "", 0 }, { "Accent", ">", 1 }, { "Legato", "leg.", 2, true }, { "Pizzicato", "pizz.", 2, true } } } };
        cubase.track(strings)->map = "Strings";
    }
    template <class Do>
    Outcome edit(Do what)
    {
        CHECK(openEdit(0).ok);
        const Outcome o = what();
        uint64_t row = 0;
        o.ok ? void(closeEdit("Test", row)) : void(dropEdit());
        return o;
    }
    std::string held(uint64_t part, double from, double to)
    {
        std::string s;
        for (const Held& h : heldIn(part, 2, from, to)) s += std::to_string((int)std::lround(h.at)) + h.name + ' ';
        return s;
    }
};

void curves()
{
    Song s;
    const ExpressionKey volume = kVolumeExpression, cc{ ExpressionKind::Cc, 11 };
    CHECK(s.edit([&] { return writeCurve(s.second, s.note, volume, { { 0, 0, true }, { 1, 0.25 } }); }).ok);
    CHECK(s.edit([&] { return writeCurve(s.second, s.note, cc, { { 0, 0.5 } }); }).ok);
    std::vector<std::optional<Played>> now = played(s.second, { s.note, 4711 });
    CHECK(now.size() == 2 && now[0] && !now[1] && now[0]->curves.size() == 2);
    const Played was = *now[0];
    CHECK(expressionNotes(s.second) == 1 && articulatedNotes(s.second) == 0);

    // As it was, with only what differs written.
    CHECK(s.edit([&] { return writeCurve(s.second, s.note, volume, {}); }).ok && played(s.second, { s.note })[0]->curves.size() == 1);
    CHECK(s.edit([&] { return playLike(s.second, { s.note }, { was }); }).ok);
    now = played(s.second, { s.note });
    CHECK(now[0]->curves.size() == 2 && samePoints(now[0]->curves[0].points, was.curves[0].points) && samePoints(now[0]->curves[1].points, was.curves[1].points));
    CHECK(!s.edit([&] { return writeCurve(s.second, s.note, cc, { { 5, 0.5 } }); }).ok);        // behind its end
}

void marks()
{
    Song s;
    CHECK(s.edit([&] { return setMark(s.second, { s.note }, { 0, "Staccato" }); }).ok && s.edit([&] { return setMark(s.second, { s.note }, { 1, "Accent" }); }).ok);
    CHECK(played(s.second, { s.note })[0]->marks == std::vector<Mark>({ { 0, "Staccato" }, { 1, "Accent" } }) || played(s.second, { s.note })[0]->marks == std::vector<Mark>({ { 1, "Accent" }, { 0, "Staccato" } }));
    CHECK(articulatedNotes(s.second) == 1 && expressionNotes(s.second) == 0);
    CHECK(s.edit([&] { return playLike(s.second, { s.note }, { Played{ {}, 0, { { 0, "Tenuto" } } } }); }).ok);
    CHECK(played(s.second, { s.note })[0]->marks == std::vector<Mark>({ { 0, "Tenuto" } }));
    CHECK(!s.edit([&] { return setMark(s.second, { s.note }, { 0, "Trill" }); }).ok && !s.edit([&] { return setMark(s.second, { s.note }, { 2, "Legato" }); }).ok);
}

void ranges()
{
    Song s;
    CHECK(s.held(s.second, 16, 32) == "16 ");
    CHECK(s.edit([&] { return setHeld(s.first, 2, "Legato", 8, 16); }).ok);
    CHECK(s.held(s.first, 0, 16) == "0 8Legato " && s.held(s.first, 10, 12) == "10Legato ");
    CHECK(s.held(s.second, 16, 32) == "16 ");           // it ends with its part, a tick before
    // One without an end goes on in the next part.
    s.cubase.part(s.first)->directions = { { 8, "Legato", 2 } };
    CHECK(s.held(s.second, 16, 32) == "16Legato ");
    CHECK(s.edit([&] { return setHeld(s.second, 2, "Pizzicato", 20, 24); }).ok && s.held(s.second, 16, 32) == "16Legato 20Pizzicato 24Legato ");
    CHECK(s.edit([&] { return setHeld(s.second, 2, "", 16, 32); }).ok && s.held(s.second, 16, 32) == "16 ");

    // One that a shortened part hides counts all the same, also in the middle of a later part; one of a muted part does not.
    FakeCubase::Part &a = *s.cubase.part(s.first), &b = *s.cubase.part(s.second);
    b.directions.clear();
    a.directions = { { 20, "Legato", 2 } };
    CHECK(s.held(s.second, 16, 32) == "16 20Legato " && s.held(s.second, 24, 32) == "24Legato ");
    CHECK(s.edit([&] { return setHeld(s.second, 2, "Pizzicato", 18, 24); }).ok && s.held(s.second, 16, 32) == "16 18Pizzicato 24Legato ");
    b.directions.clear();
    CHECK(s.held(s.second, 16, 32) == "16 20Legato ");
    a.muted = true;
    CHECK(s.held(s.second, 16, 32) == "16 ");
    a.muted = false, a.directions.clear();
    b.directions = { { 8, "Legato", 2 } };
    CHECK(s.held(s.first, 0, 16) == "0 8Legato " && s.edit([&] { return setHeld(s.first, 2, "Pizzicato", 4, 12); }).why == cunductor::say("an articulation in another part of the track holds here too"));
}

void maps()
{
    Song s;
    s.cubase.mapFiles["D:\\b.expressionmap"] = { "Brass", { { "Mute", "", 0, true } } };
    std::string name;
    CHECK(s.edit([&] { const Outcome o = loadMap("D:\\b.expressionmap", name); return o.ok ? setMap(s.strings, name) : o; }).ok && mapOfTrack(s.strings) == "Brass");
    CHECK(mapNames().size() == 2 && articulationsOf("Brass").size() == 1 && slotsOf("Brass")[0].key == 24 && slotsOf("Brass")[0].messages[0] == std::vector<int>({ 0x90, 24, 100 }));
    s.cubase.undo();
    CHECK(mapOfTrack(s.strings) == "Strings");
    CHECK(s.edit([&] { return setMap(s.strings, ""); }).ok && !mapOfTrack(s.strings) && articulatedNotes(s.second) == 0 && heldIn(s.second, 2, 16, 32).empty());
    CHECK(!s.edit([&] { return loadMap("D:\\none", name); }).ok && !s.edit([&] { return setMap(s.strings, "Nobody"); }).ok);
}

// A part that was written again has other numbers in the core: its notes are asked for by the ones we know.
void cameBack()
{
    Song s;
    s.edit([&] { return writeCurve(s.second, s.note, kVolumeExpression, { { 0, 0.1 } }); });
    const std::unique_ptr<KeptPart> kept = KeptPart::of(s.second);
    CHECK(kept && s.edit([&] { return deletePart(s.second); }).ok && !played(s.second, { s.note })[0]);
    CHECK(s.edit([&] { return kept->writeAgain(s.strings); }).ok);
    CHECK(played(s.second, { s.note })[0] && played(s.second, { s.note })[0]->curves.size() == 1);
    CHECK(s.edit([&] { return setMark(s.second, { s.note }, { 0, "Staccato" }); }).ok && s.edit([&] { return writeCurve(s.second, s.note, kVolumeExpression, {}); }).ok && s.edit([&] { return setHeld(s.second, 2, "Legato", 20, 24); }).ok);
    CHECK(played(s.second, { s.note })[0]->curves.empty() && played(s.second, { s.note })[0]->marks.size() == 1 && s.held(s.second, 16, 32) == "16 20Legato 24 ");
}

} // namespace

void expressionTests()
{
    curves();
    marks();
    ranges();
    maps();
    cameBack();
}
