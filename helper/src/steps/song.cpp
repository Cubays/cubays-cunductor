// The steps on what the whole song has once: tempo, time signatures, chords, markers and arranger sections.
#include "curves.h"
#include "list.h"

namespace cunductor::helper::steps {
namespace {

Json number(const char* description) { return Json::object().set("type", "number").set("description", description); }
Json whole(const char* description) { return Json::object().set("type", "integer").set("description", description); }
Json text(const char* description) { return Json::object().set("type", "string").set("description", description); }
Json after(const char* description) { return Json::object().set("type", "string").set("enum", Json::array().push("back").push("stay")).set("description", description); }
Json cycle() { return Json::object().set("type", "boolean").set("description", "true = the cycle marker with that number: they are counted on their own."); }

// Lists of [bar, beat, something].
Json placed(const char* description, int least, int most)
{
    return Json::object().set("type", "array").set("minItems", 1).set("maxItems", 500)
        .set("items", Json::object().set("type", "array").set("minItems", least).set("maxItems", most).set("items", Json::object())).set("description", description);
}

} // namespace

Json tempoSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("tempo.set").set("description", "Sets the tempo of the song or of some bars."));
    p.set("bpm", number("The new tempo. This or \"by\"."));
    p.set("by", number("So many BPM faster than now, below 0 slower. Changes and ramps in those bars stay, each as much faster."));
    p.set("bar", whole("Where it begins, as Cubase counts bars. Left out: the whole song gets it."));
    p.set("beat", number("The beat it begins on. Default 1."));
    p.set("bars", whole("For how many bars. Left out: up to the next tempo change."));
    p.set("ramp", Json::object().set("type", "boolean").set("description", "true = evenly up or down from the tempo there to \"bpm\", which is reached at the end of \"bars\"."));
    p.set("after", after("Behind \"bars\": \"back\" to the tempo from before (default), or \"stay\" (default for a ramp)."));
    return stepObject("Examples: {\"kind\":\"tempo.set\",\"bpm\":174}; the chorus 4 BPM faster: {\"kind\":\"tempo.set\",\"by\":4,\"bar\":33,\"bars\":8}; slower over two bars: {\"kind\":\"tempo.set\",\"bpm\":70,\"bar\":63,\"bars\":2,\"ramp\":true}. "
                      "Audio and MIDI on tracks with musical time base stay on their bars.",
                      std::move(p), { "kind" });
}

Json tempoWrite()
{
    Json p = Json::object();
    p.set("kind", kindProperty("tempo.write").set("description", "Writes several tempo changes and ramps at once."));
    p.set("points", placed("[bar, beat, BPM] or [bar, beat, BPM, \"ramp\"], rising. A tempo holds up to the next point; with \"ramp\" it goes there in a line.", 3, 4));
    p.set("from", placeProperty("[bar, beat] where the replaced range starts. Left out: the first point."));
    p.set("to", placeProperty("[bar, beat] where the replaced range ends. Left out: the last point, which then holds up to the next change. \"from\" and \"to\" without \"points\" take the changes out of the range."));
    p.set("after", after("At \"to\": \"back\" to the tempo from before (default with a \"to\" behind the last point), or \"stay\"."));
    return stepObject("The points replace those in the range, the tempo around it stays. \"old_curve\" in the answer has what was there in the same form. "
                      "Example: {\"kind\":\"tempo.write\",\"points\":[[9,1,120],[13,1,120,\"ramp\"],[17,1,90]]}",
                      std::move(p), { "kind" });
}

Json signatureSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("signature.set").set("description", "Sets the time signature of the song or of some bars."));
    p.set("signature", text("Beats per bar, a slash, the beat's note value, for example \"6/8\"."));
    p.set("bar", whole("The first bar that has it. Left out: the whole song."));
    p.set("bars", whole("For how many bars, then it is as before. Left out: up to the next change."));
    return stepObject("The steps behind it in the same task count bars as they are after it; notes, parts and markers stay where they are in time, so their bar numbers can become others. "
                      "Example: {\"kind\":\"signature.set\",\"signature\":\"7/8\",\"bar\":17,\"bars\":1}",
                      std::move(p), { "kind", "signature" });
}

Json chordsWrite()
{
    Json p = Json::object();
    p.set("kind", kindProperty("chords.write").set("description", "Writes chords onto the Chord track."));
    p.set("chords", placed("[bar, beat, name], rising, each up to the next one. Names as \"Am\", \"F#m7\", \"Bbmaj7\", \"G/B\", \"Dsus4\"; \"N.C.\" = no chord.", 3, 3));
    p.set("from", placeProperty("[bar, beat] where the replaced range starts. Left out: the first chord."));
    p.set("to", placeProperty("[bar, beat] where the replaced range ends; the chord from before goes on there. Left out: the last chord holds up to the next one there is. \"from\" and \"to\" without \"chords\" clear the range."));
    return stepObject("They replace the chords in the range; the track is made when the project has none. They sound only on tracks that follow them: write notes for the others. "
                      "\"changed_tracks\" in the answer are tracks that follow the chords and whose notes Cubase has changed with them: read those anew. "
                      "Example: {\"kind\":\"chords.write\",\"chords\":[[9,1,\"Am\"],[10,1,\"F\"],[11,1,\"C\"],[12,1,\"G\"]]}",
                      std::move(p), { "kind" });
}

Json markerCreate()
{
    Json p = Json::object();
    p.set("kind", kindProperty("marker.create").set("description", "Adds a marker, or a cycle marker over some bars."));
    p.set("name", text("Its name, for example \"Chorus\"."));
    p.set("bar", whole("The bar it stands at."));
    p.set("beat", number("Default 1."));
    p.set("bars", whole("How many bars a cycle marker covers. Left out: a plain marker."));
    return stepObject("The answer has its number. Example: {\"kind\":\"marker.create\",\"name\":\"Chorus\",\"bar\":17}", std::move(p), { "kind", "bar" });
}

Json markerChange()
{
    Json p = Json::object();
    p.set("kind", kindProperty("marker.change").set("description", "Moves or renames a marker."));
    p.set("marker", whole("Its number."));
    p.set("cycle", cycle());
    p.set("name", text("Its new name."));
    p.set("bar", whole("Where it goes. A cycle marker keeps its length."));
    p.set("beat", number("Default 1."));
    p.set("bars", whole("How many bars a cycle marker covers from now on."));
    return stepObject("What is left out stays. Example: {\"kind\":\"marker.change\",\"marker\":3,\"bar\":25}", std::move(p), { "kind", "marker" });
}

Json markerDelete()
{
    Json p = Json::object();
    p.set("kind", kindProperty("marker.delete").set("description", "Deletes a marker."));
    p.set("marker", whole("Its number."));
    p.set("cycle", cycle());
    return stepObject("Example: {\"kind\":\"marker.delete\",\"marker\":3}", std::move(p), { "kind", "marker" });
}

Json arrangerCreate()
{
    Json p = Json::object();
    p.set("kind", kindProperty("arranger.create").set("description", "Adds a section to the Arranger track."));
    p.set("name", text("Its name, for example \"Verse\"."));
    p.set("bar", whole("Its first bar."));
    p.set("beat", number("Default 1."));
    p.set("bars", whole("How many bars it covers."));
    return stepObject("The track is made when the project has none. For a song that is laid out along the time line give each part its own section, also one that comes back; the order of an arranger chain cannot be written yet. "
                      "Example: {\"kind\":\"arranger.create\",\"name\":\"Verse\",\"bar\":9,\"bars\":8}",
                      std::move(p), { "kind", "name", "bar", "bars" });
}

Json arrangerChange()
{
    Json p = Json::object();
    p.set("kind", kindProperty("arranger.change").set("description", "Moves, resizes or renames a section of the Arranger track."));
    p.set("section", whole("Its number in \"arranger\" of cunductor_song, as they were before this task."));
    p.set("name", text("Its new name."));
    p.set("bar", whole("Its new first bar. It keeps its length."));
    p.set("beat", number("Default 1."));
    p.set("bars", whole("How many bars it covers from now on."));
    return stepObject("What is left out stays. Example: {\"kind\":\"arranger.change\",\"section\":2,\"name\":\"Verse 2\"}", std::move(p), { "kind", "section" });
}

Json arrangerDelete()
{
    Json p = Json::object();
    p.set("kind", kindProperty("arranger.delete").set("description", "Deletes a section of the Arranger track, also from the chains that play it. The music there stays."));
    p.set("section", whole("Its number in \"arranger\" of cunductor_song, as they were before this task."));
    return stepObject("Example: {\"kind\":\"arranger.delete\",\"section\":2}", std::move(p), { "kind", "section" });
}

} // namespace cunductor::helper::steps
