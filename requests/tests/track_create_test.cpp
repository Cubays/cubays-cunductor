#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

void trackCreateTests()
{
    constexpr char kBass[] = "[{'kind':'track.create','type':'instrument','name':'Bass','as':'$bass'}]";
    {
        SongWorld s;
        s.cubase.addTrack(host::FakeCubase::kAudio, "Vox");
        s.run("[{'kind':'track.create','type':'instrument','name':'Bass'},{'kind':'track.create','type':'midi','name':'Keys'}]");
        CHECK(s.w.windowState() == TaskState::Done && s.cubase.tracks.size() == 3 && s.cubase.rows.size() == 1 && s.cubase.rows[0].title == "Add a bass");
        CHECK(s.cubase.track("Bass")->type == host::FakeCubase::kInstrument && s.cubase.track("Keys")->type == host::FakeCubase::kMidi);
        CHECK(s.step(0)["id"].str() == s.track("Bass") && s.step(1)["id"].str() == s.track("Keys"));
        const World::Steps& t = s.w.shown;
        CHECK(t.steps[0].title == "Instrument track Bass" && t.steps[0].effect == Effect::Create && t.steps[0].note == "No instrument yet");
        CHECK(t.steps[1].title == "MIDI track Keys" && t.steps[1].note.empty());
        CHECK(s.w.totals() == "1 new instrument track, 1 new MIDI track");
        s.putBack();
        CHECK(s.cubase.tracks.size() == 1 && s.w.windowState() == TaskState::PutBack && s.result()["state"].str() == "put_back" && s.step(0)["id"].isNull());
    }
    // What he has put on it makes it his.
    const struct { void (*change)(host::FakeCubase&); const char* why; } kHis[] = {
        { [](host::FakeCubase& c) { c.track("Bass")->name = "Sub"; }, "The track was renamed." },
        { [](host::FakeCubase& c) { c.track("Bass")->inserts.push_back("Comp"); }, "There is a plug-in on the track now." },
        { [](host::FakeCubase& c) { c.addPart(c.track("Bass")->handle, 0, 4, "Mine"); }, "There is a part on the track that is not from this task." },
        { [](host::FakeCubase& c) { c.channel(c.track("Bass")->handle).volume = -3; }, "Volume, pan or mute of the track were changed." },
    };
    for (const auto& his : kHis) {
        SongWorld s;
        s.run(kBass);
        s.cubase.edit("his", his.change);
        s.putBack();
        CHECK(s.cubase.tracks.size() == 1 && s.w.windowState() == TaskState::PutBackPart && s.stepState(0) == "changed_since");
        CHECK(s.step(0)["why"].str() == his.why && s.w.stepMessage(0) == his.why);
        CHECK(s.cubase.rows.size() == 2);       // no row for what was not done
    }
    {
        SongWorld s;                    // something of his elsewhere came after it: still ours
        s.run(kBass);
        s.cubase.edit("his", [](host::FakeCubase& c) { c.addTrack(host::FakeCubase::kAudio, "Vox"); });
        s.putBack();
        CHECK(s.cubase.tracks.size() == 1 && s.cubase.track("Vox") && s.w.windowState() == TaskState::PutBack);
        CHECK(s.cubase.rows.size() == 3 && s.cubase.rows.back().title == "Put back: Add a bass");
    }
    {
        SongWorld s;
        CHECK(s.refused("[{'kind':'track.create','type':'midi'}]") == "bad_name: The track needs a \"name\" of 1 to 100 characters.");
        CHECK(s.refused("[{'kind':'track.create','type':'midi','name':'\\u202e \\u0007'}]").starts_with("bad_name"));
        CHECK(s.refused("[{'kind':'track.create','type':'midi','name':'" + std::string(101, 'a') + "'}]").starts_with("bad_name"));
        CHECK(s.refused("[{'kind':'track.create','type':'midi','name':'" + std::string(100, 'a') + "'}]") == "taken");
        CHECK(s.refused("[{'kind':'track.create','type':'midi','name':'A','as':'bass'}]").starts_with("bad_name: A name for later steps is a $"));
        CHECK(s.refused("[{'kind':'track.create','type':'midi','name':'A','as':'$a'},{'kind':'track.create','type':'midi','name':'B','as':'$a'}]") ==
              "bad_name: This task gives the name \"$a\" to something else already.");
        CHECK(s.refusal["step"].intOr(0) == 2);
        std::string many = "[";
        for (int i = 0; i < 33; ++i) many += std::string(i ? "," : "") + "{'kind':'track.create','type':'midi','name':'T'}";
        CHECK(s.refused(many + "]").starts_with("too_many_tracks") && s.refusal["step"].intOr(0) == 33);
        CHECK(s.refused("[{'kind':'track.create','type':'midi','name':'A','as':'$a'},{'kind':'parameter.set','plugin':'$a','parameter':1,'to_value':0.5}]").starts_with("no_plugin_yet"));
        CHECK(s.cubase.tracks.empty() && s.cubase.rows.empty());

        s.propose("[{'kind':'track.create','type':'midi','name':'Bass'},{'kind':'track.create','type':'midi','name':'Bass','as':'$b'},{'kind':'part.create','track':'$b','bar':1,'bars':1}]");
        CHECK(s.w.shown.steps[2].title == "Part Bass on Bass (new, step 2)");
        s.cubase.recording = true;
        s.w.click();
        CHECK(s.cubase.tracks.empty() && s.w.windowState() == TaskState::Refused && s.w.said().find("Cubase is recording") != std::string::npos);
    }
    {
        SongWorld s;                    // Cubase refuses at the end: nothing of the edit is left, and the answer says so
        s.propose(kBass);
        s.cubase.refuse = host::FakeCubase::kLocked;
        s.w.click();
        CHECK(s.cubase.tracks.empty() && s.cubase.rows.empty() && s.stepState(0) != "done" && !s.w.offers("Put back"));
    }
}
