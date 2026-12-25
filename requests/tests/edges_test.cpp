// The borders of a part are no limits for notes and controllers; what lies outside them is left alone unless it is named.
#include <algorithm>

#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

namespace {

using Fake = host::FakeCubase;

// A part from bar 3 to bar 4 with a note before it and one behind it.
struct Cut : SongWorld {
    uint64_t part;
    Cut() : part(cubase.addPart(cubase.addTrack(Fake::kMidi, "Keys"), 8, 16, "Cut"))
    {
        for (const double at : { 6.0, 8.0, 12.0, 15.875, 16.0 }) cubase.addNote(part, { at, 0.5, 60, 100, 0 });
    }
    std::string step(const char* kind, const std::string& what = "") const { return std::string("[{'kind':'") + kind + "','part':'" + host::partId(part) + "'" + what + "}]"; }
    std::vector<double> starts()
    {
        std::vector<double> out;
        for (const auto& [n, note] : cubase.part(part)->notes) out.push_back(note.start);
        return out;
    }
    int64_t outside() { return SongWorld::step(0)["notes_outside_the_part_not_heard"].intOr(0); }
};

// The borders of a part bend nothing, and what lies outside them is left alone unless it is named.
void noteEdges()
{
    const auto moved = [](const std::string& what, const std::vector<double>& want, int64_t outside) {
        Cut s;
        s.run(s.step("notes.change", what));
        const std::vector<double> now = s.starts();
        CHECK(std::equal(now.begin(), now.end(), want.begin(), want.end(), [](double a, double b) { return std::abs(a - b) < host::kSamePlace; }) && s.outside() == outside);
        s.putBack();
        CHECK(s.starts() == (std::vector<double>{ 6, 8, 12, 15.875, 16 }) && s.w.windowState() == TaskState::PutBack);
    };
    moved(",'later':0.5", { 6, 8.5, 12.5, 16.375, 16 }, 3);
    moved(",'later':-0.5", { 6, 7.5, 11.5, 15.375, 16 }, 3);
    moved(",'grid':'1/4'", { 6, 8, 12, 16, 16 }, 3);

    Cut r;                                          // chance takes none out of the part
    r.run(r.step("notes.change", ",'random_start':1"));
    const std::vector<double> at = r.starts();
    CHECK(at.front() == 6 && at.back() == 16 && at != (std::vector<double>{ 6, 8, 12, 15.875, 16 }));
    CHECK(std::all_of(at.begin() + 1, at.end() - 1, [](double p) { return p >= 8 - host::kSamePlace && p < 16 - host::kSamePlace; }) && r.outside() == 2);

    Cut o;                                          // what is outside already goes where chance takes it
    o.run(o.step("notes.change", ",'notes':[[60,2,3],[60,5,1]],'random_start':1"));
    CHECK(o.starts().front() != 6 && o.starts().back() != 16);

    Cut n;                                          // nothing given, and one named
    n.run(n.step("notes.change", ",'velocity':50"));
    std::string velocities;
    for (const auto& [id, note] : n.cubase.part(n.part)->notes) velocities += std::to_string(note.velocity) + ' ';
    CHECK(velocities == "100 50 50 50 100 " && n.outside() == 2);
    n.run(n.step("notes.change", ",'notes':[[60,2,3]],'velocity':70"));
    CHECK(n.cubase.part(n.part)->notes.begin()->second.velocity == 70);

    Cut d;
    d.run(d.step("notes.delete"));
    CHECK(d.starts() == (std::vector<double>{ 6, 16 }) && d.outside() == 2 && d.w.shown.steps[0].title == "Delete all 3 notes in Cut on Keys");
    CHECK(d.refused(d.step("notes.delete")) == "no_such_notes: There is no such note in this part.");
    d.run(d.step("notes.delete", ",'notes':[[60,2,3]]"));
    CHECK(d.starts() == (std::vector<double>{ 16 }) && d.outside() == 1);
}

// Eight bars of 4/4 on a MIDI track.
struct Keys : SongWorld {
    uint64_t part;
    Keys() : part(cubase.addPart(cubase.addTrack(Fake::kMidi, "Keys"), 0, 32, "Line")) {}
    Fake::Part& p() { return *cubase.part(part); }
    std::string write(const std::string& what) const { return "{'kind':'controllers.write','part':'" + host::partId(part) + "','controller':1," + what + "}"; }
    std::vector<double> places()
    {
        std::vector<double> out;
        for (const Fake::Controller& c : p().controllers) out.push_back(c.at);
        return out;
    }
};

// The borders of the part hold nothing back: before it, at its very end, behind it.
void controllerEdges()
{
    for (const bool holds : { false, true }) {
        Keys s;
        s.p().start = 16;
        s.cubase.holdsInPart = holds;
        s.run("[" + s.write("'points':[[3,1,0],[5,1,40],[9,1,90],[10,1,50]]") + "]");
        if (holds) {
            CHECK(s.stepState(0) != "done" && s.step(0)["why"].str() == "the controllers cannot be read back as written");
            continue;
        }
        CHECK(s.stepState(0) == "done" && s.places() == (std::vector<double>{ 8, 16, 32, 36 }));
        s.putBack();
        CHECK(s.p().controllers.empty() && s.w.windowState() == TaskState::PutBack);
    }
    Keys e;                                         // a range that reaches past the part keeps what comes behind it
    e.p().controllers.push_back({ 0, 5 / 128.0, 1, 1, 0, 0 });
    e.run("[" + e.write("'points':[[9,1,90]],'to':[10,1]") + "]");
    CHECK(e.places() == (std::vector<double>{ 0, 32, 36 }));
    CHECK(e.refused("[" + e.write("'points':[[200,1,1]]") + "]").starts_with("bad_point: "));
}

} // namespace

void edgeTests()
{
    noteEdges();
    controllerEdges();
}
