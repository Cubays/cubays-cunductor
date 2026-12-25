// audio.cut, audio.move, audio.copy, audio.change, audio.stretch, audio_clip.set, audio_curve.write, audio_fade.shape, audio.process, audio.unprocess, audio.crossfade, audio.delete, audio.glue: audio events that are in
// the project, or that this task makes.
#include "list.h"

namespace cunductor::helper::steps {
namespace {

Json whole(const char* description) { return Json::object().set("type", "integer").set("description", description); }
Json number(const char* description) { return Json::object().set("type", "number").set("description", description); }
Json text(const char* description) { return Json::object().set("type", "string").set("description", description); }
Json place(const char* description) { return Json::object().set("type", "array").set("items", Json::object().set("type", "number")).set("minItems", 2).set("maxItems", 2).set("description", description); }
Json yesNo(const char* description) { return Json::object().set("type", "boolean").set("description", description); }
Json event() { return text("The id of an audio event or audio part from cunductor_audio (a-...), or the \"as\" of an earlier step, for example \"$second\"."); }
Json beat() { return number("The beat of that bar, from 1. Default 1."); }

} // namespace

Json audioCut()
{
    Json p = Json::object();
    p.set("kind", kindProperty("audio.cut").set("description", "Cuts an audio event in two."));
    p.set("event", event());
    p.set("bar", whole("The bar it is cut at."));
    p.set("beat", beat());
    p.set("as", asProperty("$second").set("description", "A name later steps of this task can use for the second half, for example \"$second\"."));
    return stepObject("In later steps \"event\" means the first half and \"as\" the second one. The answer gives new ids: \"id\" is the second half, \"first\" the first one; the id from before is over. "
                      "To cut a piece out, cut twice and delete the middle. Example: {\"kind\":\"audio.cut\",\"event\":\"a-...\",\"bar\":9,\"as\":\"$second\"}, then {\"kind\":\"audio.move\",\"event\":\"$second\",\"bar\":11}",
                      std::move(p), { "kind", "event", "bar" });
}

Json audioMove()
{
    Json p = Json::object();
    p.set("kind", kindProperty("audio.move").set("description", "Moves an audio event to another place, another audio track, or both."));
    p.set("event", event());
    p.set("bar", whole("The bar it starts at from now on. Left out: it stays."));
    p.set("beat", beat());
    p.set("track", trackProperty().set("description", "Another audio track: an id (t-...) or the \"as\" of an earlier track.create. Left out: the same track."));
    return stepObject("The automation of the track stays where it is. On another track the event has a new id, see \"id\" in the answer, and no crossfade.", std::move(p), { "kind", "event" });
}

Json audioCopy()
{
    Json p = Json::object();
    p.set("kind", kindProperty("audio.copy").set("description", "Copies an audio event, once, several times in a row, or up to a place."));
    p.set("event", event());
    p.set("bar", whole("The bar the copy starts at. Left out: right after the original."));
    p.set("beat", beat());
    p.set("times", whole("How many copies, one right after the other, 1 to 256. Default 1."));
    p.set("to", place("Instead of \"times\": repeat it up to [bar, beat]; the last copy is cut there. \"Until bar 33\" is [33, 1]."));
    p.set("shared", yesNo("Only for an audio part: true = shared copies, a change in one shows in all of them. They stay on its track, behind it, and keep its name. Default false."));
    p.set("track", trackProperty().set("description", "Another audio track for the copy: an id (t-...) or the \"as\" of an earlier track.create. Left out: the same track."));
    p.set("name", text("The name of the copies, up to 100 characters. Left out: that of the original."));
    p.set("as", asProperty("$copy").set("description", "A name later steps of this task can use for the copy, for example \"$copy\"; with several copies the next ones are \"$copy-2\", \"$copy-3\"."));
    return stepObject("Copies an event with its volume, fades, pitch and stretch as they are at this step. Changing a copy leaves the original alone. The copies come without a crossfade.", std::move(p), { "kind", "event" });
}

Json audioChange()
{
    Json p = Json::object();
    p.set("kind", kindProperty("audio.change").set("description", "Changes an audio event: its two ends, volume, fades, pitch, mute, name."));
    p.set("event", event());
    p.set("start", place("Trim or draw out the left end to [bar, beat]. The sound stays where it is; audio.move moves it."));
    p.set("end", place("Trim or draw out the right end to [bar, beat]. No further than its file has sound."));
    p.set("volume", text("Its own volume, before the track's effects and fader: \"-3 dB\", \"0 dB\" for none, \"-oo\" for silence."));
    p.set("volume_by", text("Louder or softer than now: \"-3 dB\", \"+2 dB\"."));
    p.set("fade_in", number("The length of the fade in, in beats. 0 = none."));
    p.set("fade_out", number("The length of the fade out, in beats, up to the end of the event. 0 = none."));
    p.set("pitch", number("Its pitch in semitones against the file, -24 to 24; 0 = as in the file. The length stays."));
    p.set("transpose", number("So many semitones higher than now, below 0 lower. 12 is an octave."));
    p.set("mute", yesNo("true = muted."));
    p.set("name", text("Another name, up to 100 characters. \"\" = the name of its file."));
    return stepObject("At least one of them besides \"event\". What is left out stays. An audio part (\"audio_part\") takes only \"start\", \"end\", \"mute\" and \"name\". "
                      "Example: {\"kind\":\"audio.change\",\"event\":\"a-...\",\"volume_by\":\"-3 dB\",\"fade_out\":2}",
                      std::move(p), { "kind", "event" });
}

Json audioStretch()
{
    Json p = Json::object();
    p.set("kind", kindProperty("audio.stretch").set("description", "Makes an audio event longer or shorter without changing its pitch or what it plays."));
    p.set("event", event());
    p.set("factor", number("So many times as long as now: 2 is half as fast, 0.5 twice as fast."));
    p.set("bars", whole("The new length in whole bars."));
    p.set("end", place("Where it ends from now on, [bar, beat]."));
    p.set("bpm", number("The tempo it is to have. It needs the tempo of the file: \"bpm\" in \"files\" of cunductor_audio, or \"file_bpm\"."));
    p.set("file_bpm", number("With \"bpm\": the tempo of the file, when Cubase does not know it or is wrong."));
    return stepObject("Takes one of \"factor\", \"bars\", \"end\" and \"bpm\". The start stays. A tenth to ten times the length in the file.", std::move(p), { "kind", "event" });
}

Json audioClipSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("audio_clip.set").set("description", "Sets up the file behind an audio event: whether it follows the tempo of the project, its own tempo, its time signature and its length in bars."));
    p.set("event", event().set("description", "The id of any audio event that shows the file, from cunductor_audio (a-...), or the \"as\" of an earlier step. Every other event of that file changes too."));
    p.set("musical_mode", yesNo("false = it plays as fast as the file, for a single hit, an effect, a voice, and audio.stretch and trimming work. true = Cubase stretches it to the tempo of the project, for a loop; "
                                "it needs the tempo of the file. Cubase 16 shows it as Follow Tempo."));
    p.set("bpm", number("The tempo of the file itself, 20 to 500."));
    p.set("signature", text("The time signature of the file itself, for example \"3/4\"."));
    p.set("bars", whole("Instead of \"bpm\": how many whole bars the whole file is long; its tempo follows from that."));
    p.set("beats", whole("With or without \"bars\": the beats on top, less than a bar."));
    return stepObject("At least one of them besides \"event\". It counts for every audio event of that file, on all tracks. Where Musical Mode goes on, or is on while the tempo of the file changes, each of them gets as many bars as "
                      "its sound has at that tempo and loses its own stretch; where it goes off, each plays the same piece at the speed of the file. The answer has all of them with their places now. "
                      "Example: {\"kind\":\"audio_clip.set\",\"event\":\"a-...\",\"musical_mode\":true,\"bars\":4}",
                      std::move(p), { "kind", "event" });
}

Json audioCurveWrite()
{
    Json p = Json::object();
    p.set("kind", kindProperty("audio_curve.write").set("description", "Draws the volume curve inside an audio event, on top of its \"volume\". It moves and is copied with the event."));
    p.set("event", event());
    p.set("points", Json::object().set("type", "array").set("maxItems", 500)
          .set("items", Json::object().set("type", "array").set("minItems", 3).set("maxItems", 4).set("items", Json::object()))
          .set("description", "The whole curve: [bar, beat, dB] or [bar, beat, dB, shape], rising, bars of the project, none outside of the event. dB from -60 to 24, 0 = as without a curve, \"-oo\" the lowest. Before the first point its value holds, "
                              "after the last one that of the last. The shape says how it goes on to the next point: \"ramp\" (left out: this), \"step\", \"slow_start\", \"fast_start\" or [x, y], as in automation.write. [] takes the curve away."));
    return stepObject("Replaces the curve that is there: read it before with cunductor_audio (\"volume_curve\") to keep a part of it. For a curve of the whole track take automation.write. "
                      "Example, a swell: {\"kind\":\"audio_curve.write\",\"event\":\"a-...\",\"points\":[[9,1,\"-oo\"],[10,1,0,\"step\"]]}",
                      std::move(p), { "kind", "event", "points" });
}

Json audioFadeShape()
{
    Json p = Json::object();
    p.set("kind", kindProperty("audio_fade.shape").set("description", "Gives the fade in or the fade out of an audio event another shape than a straight line. Its length stays, that is audio.change."));
    p.set("event", event());
    p.set("fade", Json::object().set("type", "string").set("enum", Json::array().push("in").push("out")));
    p.set("points", Json::object().set("type", "array").set("minItems", 2).set("maxItems", 100)
          .set("items", Json::object().set("type", "array").set("minItems", 2).set("maxItems", 2).set("items", Json::object().set("type", "number")))
          .set("description", "[x, y] with x from 0 to 1 over the length of the fade, y from 0 (silent) to 1 (full). A fade in goes from [0, 0] to [1, 1], a fade out from [0, 1] to [1, 0]."));
    p.set("way", Json::object().set("type", "string").set("enum", Json::array().push("lines").push("spline").push("damped"))
          .set("description", "How it goes through the points: straight lines (left out: this), a round curve, or a round curve that does not swing over its points."));
    return stepObject("The event needs that fade already, or an earlier step gives it one. A fade out that falls fast first: {\"kind\":\"audio_fade.shape\",\"event\":\"a-...\",\"fade\":\"out\",\"points\":[[0,1],[0.3,0.35],[1,0]],\"way\":\"damped\"}",
                      std::move(p), { "kind", "event", "fade", "points" });
}

Json audioProcess()
{
    const auto of = [](std::initializer_list<const char*> all) {
        Json j = Json::array();
        for (const char* one : all) j.push(one);
        return Json::object().set("type", "string").set("enum", std::move(j));
    };
    Json one = Json::object();
    one.set("do", of({ "reverse", "gain", "normalize", "silence", "invert_phase", "remove_dc", "stereo_flip", "fade_in", "fade_out", "envelope", "resample", "time_stretch", "pitch_shift" }));
    one.set("db", number("\"gain\": so much louder, below 0 softer. \"normalize\": the peak it comes to, for example -1."));
    one.set("lufs", number("\"normalize\", instead of \"db\": the loudness it comes to, for example -14."));
    one.set("channel", of({ "left", "right" }).set("description", "\"invert_phase\": only this one. Left out: both."));
    one.set("flip", of({ "swap", "left_to_both", "right_to_both", "merge", "subtract" }).set("description", "\"stereo_flip\", only for stereo audio. Left out: swap. merge: mono on both sides; subtract: only what the sides do not share."));
    one.set("points", Json::object().set("type", "array").set("minItems", 2).set("maxItems", 100)
            .set("items", Json::object().set("type", "array").set("minItems", 2).set("maxItems", 2).set("items", Json::object().set("type", "number")))
            .set("description", "\"envelope\", and \"fade_in\" and \"fade_out\" for another shape than a straight line: [x, y], x from 0 to 1 over the length of the event, y from 0 (silent) to 1 (as it is)."));
    one.set("way", of({ "lines", "spline", "damped" }).set("description", "How it goes through the \"points\", as in audio_fade.shape. Left out: lines."));
    one.set("hz", number("\"resample\": the new sample rate. As on a tape, half of the rate is twice as fast and an octave up. Not for a file in Musical Mode."));
    one.set("factor", number("\"time_stretch\": 2 is twice as long, 0.1 to 10. The pitch stays, and the event gets that length."));
    one.set("semitones", number("\"pitch_shift\": -24 to 24; 0.5 is 50 cents. The length stays."));
    one.set("algorithm", text("\"time_stretch\" and \"pitch_shift\": the name of one of Cubase's algorithms, for example \"elastique Pro - Tape\"; a wrong one is answered with all of them. Left out: the usual one."));
    Json p = Json::object();
    p.set("kind", kindProperty("audio.process").set("description", "Processes the sound of audio events with Cubase's Direct Offline Processing. The file on the disk stays as it is."));
    p.set("events", Json::object().set("type", "array").set("items", event()).set("minItems", 1).set("description", "The audio events that get all of the \"processes\"."));
    p.set("processes", Json::object().set("type", "array").set("minItems", 1).set("maxItems", 32)
          .set("items", Json::object().set("type", "object").set("properties", std::move(one)).set("required", Json::array().push("do")).set("additionalProperties", false))
          .set("description", "Done one after the other, behind those the event has already."));
    return stepObject("One step for all of it is one entry in the Edit History. For what is only a setting take audio.change, audio.stretch or audio_curve.write: volume, fades, pitch and length without computing. "
                      "Of several events with the same sound only those named here are processed; they get a version of their own (\"new_version\" in the answer). "
                      "Example: {\"kind\":\"audio.process\",\"events\":[\"a-...\"],\"processes\":[{\"do\":\"reverse\"},{\"do\":\"normalize\",\"db\":-1}]}",
                      std::move(p), { "kind", "events", "processes" });
}

Json audioUnprocess()
{
    Json p = Json::object();
    p.set("kind", kindProperty("audio.unprocess").set("description", "Takes processes of audio.process, or of the user, off audio events again. Cubase computes the others anew."));
    p.set("events", Json::object().set("type", "array").set("items", event()).set("minItems", 1).set("description", "The audio events."));
    p.set("processes", Json::object().set("type", "array").set("items", Json::object().set("type", "integer")).set("minItems", 1)
          .set("description", "Which ones: their places in \"processes\" of cunductor_audio, 1 = the first. Left out: all."));
    return stepObject("Plug-ins in that list can be taken off too. Example: {\"kind\":\"audio.unprocess\",\"events\":[\"a-...\"],\"processes\":[2]}", std::move(p), { "kind", "events" });
}

Json audioCrossfade()
{
    Json p = Json::object();
    p.set("kind", kindProperty("audio.crossfade").set("description", "Crossfades two audio events of one track over their overlap, or takes the crossfade off."));
    p.set("event", event());
    p.set("with", event().set("description", "The other one, in either order."));
    p.set("on", yesNo("false = take the crossfade off. Default true."));
    return stepObject("The two have to overlap, and the crossfade is as long as the overlap. When they only touch, draw one of them over the other in a step before, for example "
                      "{\"kind\":\"audio.change\",\"event\":\"a-1\",\"end\":[9,1.5]}, then {\"kind\":\"audio.crossfade\",\"event\":\"a-1\",\"with\":\"a-2\"}",
                      std::move(p), { "kind", "event", "with" });
}

Json audioDelete()
{
    Json p = Json::object();
    p.set("kind", kindProperty("audio.delete").set("description", "Deletes an audio event or audio part. The file stays."));
    p.set("event", event());
    return stepObject("Deletes one event. Once something else was changed in Cubase, Put back brings it back as a copy with another id.", std::move(p), { "kind", "event" });
}

Json audioGlue()
{
    Json p = Json::object();
    p.set("kind", kindProperty("audio.glue").set("description", "Makes one out of several audio events or audio parts of one track."));
    p.set("events", Json::object().set("type", "array").set("items", event()).set("minItems", 2).set("maxItems", 64).set("description", "2 to 64 of them, in any order."));
    p.set("as", asProperty("$whole").set("description", "A name later steps of this task can use for the whole, for example \"$whole\". The first one from the left means it too."));
    return stepObject("The two halves of a cut are one audio event again; anything else becomes an audio part with the events in it (\"audio_part\": true in the answer), and those cannot be changed one by one any more. "
                      "The whole has a new id. Only Undo in Cubase takes it back.", std::move(p), { "kind", "events" });
}

} // namespace cunductor::helper::steps
