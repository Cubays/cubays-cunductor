// The example of the goal: one new bass track with an instrument and 46 notes, the drums 2 dB down.
#include "check.h"
#include "fake_project.h"
#include "script_step.h"

namespace cunductor::edit::test {
namespace {

constexpr int kTurnsToLoad = 6;

struct Song {
    FakeHost    host;
    TaskBook    book{ host };
    Project     project;
    int         drums = project.add("Drums");
    TrackRef    bass = std::make_shared<int>(0);
    std::map<int, Note> notes = riff();
    std::string id;

    static std::map<int, Note> riff()
    {
        std::map<int, Note> notes;
        for (int i = 0; i < 46; ++i) notes[i * 120] = { 36 + i % 5, 100 };
        return notes;
    }

    Proposed propose(size_t takes = SIZE_MAX)
    {
        project.at(drums)->volume = -6.0;
        Task t;
        t.title = "New bass, drums 2 dB down";
        t.project = host.project;
        t.steps.push_back(std::make_unique<CreateTrack>(project, "Bass", bass));
        t.steps.push_back(std::make_unique<LoadInstrument>(project, bass, "Retrologue", kTurnsToLoad));
        t.steps.push_back(std::make_unique<WriteNotes>(project, bass, notes, takes));
        t.steps.push_back(std::make_unique<SetVolume>(project, drums, -8.0));
        const Proposed p = book.propose(std::move(t));
        id = p.id;
        return p;
    }
    Receipt get() { return *book.receipt(id); }
    double drumVolume() { return project.at(drums)->volume; }
};

void wholeTask()
{
    Song song;
    CHECK(song.propose().refusal == Refusal::None);
    const Summary s = song.get().shown;
    CHECK(s.tallies.size() == 4);
    CHECK(s.tallies[0].noun == "track" && s.tallies[0].count == 1);
    CHECK(s.tallies[1].noun == "instrument" && s.tallies[1].count == 1);
    CHECK(s.tallies[2].noun == "note" && s.tallies[2].count == 46 && s.tallies[2].action == Action::Create);
    CHECK(s.tallies[3].noun == "volume" && s.tallies[3].action == Action::Change);
    CHECK((s.destructive == std::vector<size_t>{ 3 }));
    CHECK(s.steps[3].what.old.text == "-6 dB" && s.steps[3].what.wanted.text == "-8 dB");
    CHECK(!s.steps[0].checkedInPart && s.steps[1].checkedInPart && s.steps[2].checkedInPart);
    CHECK(s.steps[1].unchecked == "whether the new track takes Retrologue");
    CHECK(!s.steps[3].checkedInPart);
    CHECK(song.project.tracks.size() == 1);

    CHECK(song.book.apply(song.id) == Refusal::None);
    CHECK(song.project.tracks.size() == 2 && song.project.at(*song.bass)->instrument.empty());
    CHECK(song.drumVolume() == -6.0);
    const int turns = run(song.book, song.host);
    CHECK(turns > kTurnsToLoad);
    const Receipt r = song.get();
    CHECK(r.state == State::Done);
    for (const StepRecord& step : r.steps) CHECK(step.apply.result == Result::Applied);
    CHECK(song.project.at(*song.bass)->instrument == "Retrologue");
    CHECK(song.project.at(*song.bass)->notes.size() == 46 && song.drumVolume() == -8.0);
    CHECK(r.canPutBack());
}

void failureInTheMiddle()
{
    Song song;
    song.propose(30);
    song.book.apply(song.id);
    run(song.book, song.host);
    Receipt r = song.get();
    CHECK(r.state == State::Stopped && r.failedStep == 2u);
    CHECK(r.steps[2].apply.result == Result::NotConfirmed && r.steps[2].apply.detail == "30 of 46 notes");
    CHECK(r.steps[3].apply.result == Result::None && song.drumVolume() == -6.0);
    CHECK(song.project.at(*song.bass)->notes.size() == 30);

    CHECK(song.book.putBack(song.id) == Refusal::None);
    run(song.book, song.host);
    r = song.get();
    CHECK(r.state == State::PutBack && !r.canPutBack());
    CHECK(song.project.tracks.size() == 1 && song.drumVolume() == -6.0);
}

void afterHeChangedANote()
{
    Song song;
    song.propose();
    song.book.apply(song.id);
    run(song.book, song.host);
    song.project.at(*song.bass)->notes[240].velocity = 40;

    CHECK(song.book.putBack(song.id) == Refusal::None);
    run(song.book, song.host);
    Receipt r = song.get();
    CHECK(song.drumVolume() == -6.0);
    CHECK(song.project.at(*song.bass)->notes.size() == 1 && song.project.at(*song.bass)->notes[240].velocity == 40);
    CHECK(song.project.at(*song.bass)->instrument == "Retrologue");
    CHECK(r.steps[3].back.result == Result::Applied);
    CHECK(r.steps[2].back.result == Result::Partly);
    CHECK(r.steps[2].back.detail == "1 note changed since and stays");
    CHECK(r.steps[1].back.refusal == Refusal::Needed && r.steps[0].back.refusal == Refusal::Needed);
    CHECK(r.state == State::PutBack && r.canPutBack());

    song.project.at(*song.bass)->notes.clear();  // he deletes his note and asks again
    CHECK(song.book.putBack(song.id) == Refusal::None);
    run(song.book, song.host);
    r = song.get();
    CHECK(r.steps[2].back.result == Result::NothingThere);
    CHECK(song.project.tracks.size() == 1 && !r.canPutBack());
}

}  // namespace

void exampleTests()
{
    wholeTask();
    failureInTheMiddle();
    afterHeChangedANote();
}

}  // namespace cunductor::edit::test
