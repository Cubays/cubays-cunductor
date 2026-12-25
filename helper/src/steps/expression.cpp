// expression.write, articulation.set, expression_map.set: how notes are played.
#include "curves.h"
#include "list.h"

namespace cunductor::helper::steps {
namespace {

Json text(const char* description) { return Json::object().set("type", "string").set("description", description); }

} // namespace

Json expressionWrite()
{
    Json p = Json::object();
    p.set("kind", kindProperty("expression.write").set("description", "Writes one Note Expression: a curve that belongs to a single note and moves with it, for example a swell inside each note."));
    setWhich(p);
    p.set("expression", text("What the instrument calls it (\"expressions\" of cunductor_notes with \"expression\": true), for example \"Volume\", \"Pan\", \"Tuning\"; or \"CC 11\", \"pitch bend\", \"aftertouch\", \"poly pressure\"."));
    p.set("points", Json::object().set("type", "array").set("maxItems", 200)
          .set("items", Json::object().set("type", "array").set("minItems", 2).set("maxItems", 3).set("items", Json::object()))
          .set("description", "[position, value] or [position, value, \"step\"], rising. The position goes from 0, the start of the note, to 1, its end, so one shape fits notes of any length. "
                              "Volume is in dB, 0 = as without it, at most 12, \"-oo\" = silence; Tuning in semitones; pan and pitch bend from -1 to 1, 0 = the middle; all others from 0 to 1. "
                              "Between two points runs a line; \"step\" holds the value instead. One point [0, value] is one value for the whole note. Left out: this expression is taken off the notes."));
    p.set("in", Json::object().set("type", "string").set("enum", Json::array().push("note").push("beats")).set("description", "\"beats\" = the positions are beats from the start of each note; what lies behind the end of a shorter note is cut. Default \"note\"."));
    return stepObject("Gives the notes that fit everything given in \"from_bar\", \"to_bar\", \"lowest\", \"highest\", \"channel\", \"selected\" and \"notes\" this curve, in place of the one of the same name; nothing given means every note of the part. "
                      "One expression per step. For a curve over a whole phrase take controllers.write or the volume of the track. A swell in each note: "
                      "{\"kind\":\"expression.write\",\"part\":\"$line\",\"expression\":\"Volume\",\"points\":[[0,-20],[0.7,0],[1,-9]]}",
                      std::move(p), { "kind", "part", "expression" });
}

Json articulationSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("articulation.set").set("description", "Sets an articulation of the track's expression map: staccato, legato, pizzicato and the like."));
    setWhich(p);
    p.set("articulation", text("Its name in the map (\"articulations\" of cunductor_notes with \"expression\": true), or \"none\" to clear."));
    p.set("group", Json::object().set("description", "The group by its name or number: with \"none\" the one that is cleared, else only needed when two groups have the same name in them. Without it \"none\" clears all groups."));
    p.set("from", placeProperty("[bar, beat] where a range starts. Instead of \"from_bar\"."));
    p.set("to", placeProperty("[bar, beat] where the range ends, not included."));
    return stepObject("The map says what an articulation belongs to, and the step follows it: to single notes (\"for\": \"notes\"), then every meant note gets it; or to a range (\"for\": \"range\"), then it holds for every note from there to there. "
                      "\"holds_for\" of the answer says which it was. It takes the place of the one of its group. Legato in bars 5 to 9: "
                      "{\"kind\":\"articulation.set\",\"part\":\"m-...\",\"articulation\":\"Legato\",\"from_bar\":5,\"to_bar\":9}. Without an expression map on the track there are none: expression_map.set, or change the notes themselves (notes.change \"length\" for staccato).",
                      std::move(p), { "kind", "part", "articulation" });
}

Json expressionMapSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("expression_map.set").set("description", "Gives an instrument or MIDI track an expression map, which says how the articulations of its sound library are reached."));
    p.set("track", trackProperty());
    p.set("map", text("The name of a map the project has (\"maps\" of cunductor_notes with \"expression\": true), or \"none\"."));
    p.set("file", text("Instead: the whole path of an .expressionmap file on this computer. The map goes into the project, where it stays also after Put back."));
    return stepObject("One of \"map\" and \"file\". The answer has the \"map\" as the project calls it. Articulations of a map from a file go into a second task, once it is known what it offers.", std::move(p), { "kind", "track" });
}

} // namespace cunductor::helper::steps
