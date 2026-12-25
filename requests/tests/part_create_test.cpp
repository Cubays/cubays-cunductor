#include "song_world.h"

using namespace cunductor;
using namespace cunductor::requests;

void partCreateTests()
{
    {
        SongWorld s;
        s.cubase.signatures[3] = { 3, 4 };
        const uint64_t keys = s.cubase.addTrack(host::FakeCubase::kMidi, "Keys");
        s.cubase.addPart(keys, 0, 4, "Old");
        s.run("[{'kind':'part.create','track':'" + s.track("Keys") + "','bar':2,'bars':2,'name':'Line'}]");
        const auto ids = host::partsOf(keys);
        CHECK(ids.size() == 2 && s.cubase.part(ids[1])->start == 4 && s.cubase.part(ids[1])->end == 11 && s.cubase.part(ids[1])->name == "Line");
        CHECK(s.w.shown.steps[0].title == "Part Line on Keys" && s.w.shown.steps[0].rows[0].newValue->text == "bars 2 to 3" && s.w.shown.steps[0].warning.empty());
        CHECK(s.step(0)["id"].str() == host::partId(ids[1]) && s.cubase.rows.size() == 1);
        s.putBack();
        CHECK(host::partsOf(keys).size() == 1 && s.w.windowState() == TaskState::PutBack);

        s.propose("[{'kind':'part.create','track':'" + s.track("Keys") + "','bar':1,'bars':1},{'kind':'part.create','track':'" + s.track("Keys") + "','bar':1,'bars':2}]");
        CHECK(s.w.shown.steps[0].title == "Part Keys on Keys" && s.w.shown.steps[0].warning == "It lies on top of the part \"Old\"." && s.w.shown.steps[0].rows[0].newValue->text == "bar 1");
        CHECK(s.w.shown.steps[1].warning == "It lies on top of the part \"Keys\"." );
    }
    const struct { void (*change)(host::FakeCubase&); const char* why; const char* state; } kHis[] = {
        { [](host::FakeCubase& c) { c.track("Keys")->parts.begin()->second.end = 12; }, "The part was moved, resized or renamed.", "changed_since" },
        { [](host::FakeCubase& c) { c.track("Keys")->parts.begin()->second.name = "Mine"; }, "The part was moved, resized or renamed.", "changed_since" },
        { [](host::FakeCubase& c) { c.addNote(c.track("Keys")->parts.begin()->first, { 0, 1, 60, 90, 0 }); }, "There are notes in the part that are not from this task.", "changed_since" },
        { [](host::FakeCubase& c) { c.track("Keys")->parts.begin()->second.locked = true; }, "The part is locked in Cubase.", "kept" },
    };
    for (const auto& his : kHis) {
        SongWorld s;
        s.run("[{'kind':'track.create','type':'midi','name':'Keys','as':'$k'},{'kind':'part.create','track':'$k','bar':1,'bars':2,'as':'$p'}]");
        s.cubase.edit("his", his.change);
        s.putBack();
        CHECK(s.cubase.track("Keys") && s.cubase.track("Keys")->parts.size() == 1 && s.w.windowState() == TaskState::PutBackPart);
        CHECK(s.stepState(1) == his.state && s.step(1)["why"].str() == his.why);
        CHECK(s.stepState(0) == "kept");       // it holds his part now
    }
    {
        SongWorld s;
        s.cubase.addTrack(host::FakeCubase::kAudio, "Vox");
        s.cubase.addTrack(host::FakeCubase::kMidi, "Keys");
        const std::string on = "[{'kind':'part.create','track':'" + s.track("Keys") + "',";
        CHECK(s.refused(on + "'bar':1}]").starts_with("bad_step") && s.refused(on + "'bar':1,'bars':0}]").starts_with("bad_step") && s.refused(on + "'bar':1.5,'bars':1}]").starts_with("bad_step"));
        CHECK(s.refused(on + "'bar':0,'bars':1}]").starts_with("out_of_range: The project goes from bar 1 to bar 100."));
        CHECK(s.refused(on + "'bar':100,'bars':1}]") == "taken" && s.refused(on + "'bar':100,'bars':2}]").starts_with("out_of_range"));
        s.cubase.cut = 1;                           // the project ends inside bar 100
        CHECK(s.refused(on + "'bar':100,'bars':1}]") == "out_of_range: The project ends in the middle of bar 100, so the part would not fit. The user can make the project longer in Project Setup.");
        CHECK(s.refused(on + "'bar':98,'bars':2}]") == "taken");
        s.cubase.cut = 0;
        CHECK(s.refused(on + "'bar':2,'bars':9223372036854775807}]").starts_with("out_of_range") && s.refused(on + "'bar':-9223372036854775807,'bars':1}]").starts_with("out_of_range"));
        CHECK(s.refused("[{'kind':'part.create','track':'" + s.track("Vox") + "','bar':1,'bars':1}]").starts_with("wrong_kind"));
        CHECK(s.refused("[{'kind':'part.create','track':'$x','bar':1,'bars':1}]") == "unknown_name: No earlier step of this task makes something with \"as\": \"$x\".");
        CHECK(s.refused("[{'kind':'part.create','track':'nope','bar':1,'bars':1}]").starts_with("unknown_id"));
        CHECK(s.refused(on + "'bar':1,'bars':1,'as':'$p'},{'kind':'part.create','track':'$p','bar':1,'bars':1}]") == "wrong_kind: \"$p\" is a part. Here goes a track.");

        // 100 characters of three bytes: longer than what Cubays reads of a part's name.
        std::string lang;
        for (int i = 0; i < 100; ++i) lang += "\xe9\x9f\xb3";
        s.run(on + "'bar':1,'bars':1,'name':'" + lang + "'}]");
        CHECK(s.w.windowState() == TaskState::Done && s.cubase.track("Keys")->parts.begin()->second.name == lang);
        s.putBack();
        CHECK(s.w.windowState() == TaskState::PutBack && s.cubase.track("Keys")->parts.empty());

        s.propose(on + "'bar':1,'bars':1}]");      // deleted between the window and the click
        s.cubase.tracks.pop_back();
        s.w.click();
        CHECK(s.w.windowState() == TaskState::Refused && s.cubase.rows.empty());
    }
}
