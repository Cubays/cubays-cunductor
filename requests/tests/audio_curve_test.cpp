// audio_curve.write and audio_fade.shape: what is drawn in an audio event.
#include "audio_song.h"
#include "cunductor/requests.h"

using namespace cunductor;
using namespace cunductor::requests;
using namespace cunductor::requests::audio_song;

namespace {

// "Verse" is on Vox from bar 2 to 6, "Clap" from bar 9 to 10.
struct Drawn : Song {
    std::string curve(const std::string& points) const { return "{'kind':'audio_curve.write'," + of(verse) + ",'points':" + points + "}"; }
    std::string fade(const std::string& what) const { return "{'kind':'audio_fade.shape'," + of(verse) + ',' + what + '}'; }
    Json read()                         // as cunductor_audio tells it
    {
        Request r;
        r.op = "audio";
        r.args = Json::object().set("track", host::trackId(vox));
        const Work work = answer(r);
        for (int i = 0; i < 1000; ++i)
            if (const auto reply = work()) return reply->result["events"].items()[0];
        return {};
    }
    void undoAndRedo()
    {
        cubase.undo();
        later();
        CHECK(w.windowState() == TaskState::PutBack);
        cubase.redo();
        later();
        CHECK(w.windowState() == TaskState::Done);
    }
};

void volumeCurve()
{
    Drawn s;
    s.run("[" + s.curve("[[2,1,'-oo'],[3,1,0,'slow_start'],[4,1,'-6 dB','step']]") + "]");
    const std::vector<Fake::Audio::Point>& drawn = s.cubase.audio(s.verse)->drawn;
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.rows.size() == 1 && drawn.size() == 3);
    CHECK(drawn[0].at == 4 && drawn[0].db == -60 && drawn[0].flags == 0 && drawn[1].flags == 1 && drawn[1].y < 0.5f && drawn[2].db == -6 && drawn[2].flags == 2);
    const Change& shown = s.w.shown.steps[0];
    CHECK(shown.title == "Draw the volume curve of Verse on Vox" && shown.rows[0].oldValue->text == "no volume curve" && shown.rows[0].newValue->text == "-oo dB rising to 0 dB falling to -6 dB");
    CHECK(s.read()["volume_curve"]["list"].dump() == "[[2,1,\"-oo\",\"ramp\"],[3,1,0,\"slow_start\"],[4,1,-6,\"step\"]]");
    s.undoAndRedo();
    s.putBack();
    CHECK(s.w.windowState() == TaskState::PutBack && s.cubase.audio(s.verse)->drawn.empty());
    s.w.finish();

    s.run("[" + s.curve("[[2,1,-3]]") + "]");
    s.w.finish();
    s.run("[" + s.curve("[]") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.audio(s.verse)->drawn.empty() && s.w.shown.steps[0].title == "Remove the volume curve of Verse on Vox");
    s.w.finish();
    CHECK(s.says("[" + s.curve("[]") + "]", "no_change", "No volume curve") && s.says("[" + s.curve("[[1,1,0]]") + "]", "out_of_range", "outside"));
    CHECK(s.says("[" + s.curve("[[2,1,30]]") + "]", "bad_step", "-60 to 24") && s.says("[" + s.curve("[[3,1,0],[2,1,0]]") + "]", "bad_step", "not after the one before"));
    // Where the event is by then.
    s.run("[{'kind':'audio.move'," + s.of(s.verse) + ",'bar':20}," + s.curve("[[21,1,0]]") + "]");
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.audio(s.verse)->drawn.size() == 1);
}

void fadeShape()
{
    Drawn s;
    CHECK(s.says("[" + s.fade("'fade':'out','points':[[0,1],[1,0]]") + "]", "no_fade", "audio.change"));
    s.run("[{'kind':'audio.change'," + s.of(s.verse) + ",'fade_out':4}," + s.fade("'fade':'out','points':[[0,1],[0.3,0.35],[1,0]],'way':'damped'") + "]");
    const Fake::Audio& a = *s.cubase.audio(s.verse);
    CHECK(s.w.windowState() == TaskState::Done && s.cubase.rows.size() == 1 && a.shapes[1].size() == 3 && a.ways[1] == 3 && a.shapes[0].empty());
    CHECK(s.w.shown.steps[1].title == "Shape the fade out of Verse on Vox" && s.w.shown.steps[1].rows[0].newValue->text == "3 points");
    CHECK(s.read()["fade_out_shape"].dump() == "{\"way\":\"damped\",\"points\":[[0,1],[0.3,0.35],[1,0]]}" && s.read()["fade_in_shape"].isNull());
    s.undoAndRedo();
    s.w.finish();
    CHECK(s.says("[" + s.fade("'fade':'in','points':[[0,0],[1,1]]") + "]", "no_fade", "fade_in") && s.says("[" + s.fade("'fade':'out','points':[[0,1],[0.9,0]]") + "]", "bad_step", "x 1"));
    CHECK(s.says("[" + s.fade("'fade':'out','points':[[0,1],[1,2]]") + "]", "bad_step", "0 to 1") && s.says("[" + s.fade("'fade':'out','points':[[0,1],[1,0]],'way':'x'") + "]", "bad_step", "way"));
}

} // namespace

void audioCurveTests()
{
    volumeCurve();
    fadeShape();
}
