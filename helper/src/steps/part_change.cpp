// part.copy, part.move, part.rename, part.mute, part.delete, part.split, part.glue: parts that are in the project, or that this task makes.
#include "list.h"

namespace cunductor::helper::steps {
namespace {

Json whole(const char* description) { return Json::object().set("type", "integer").set("description", description); }
Json number(const char* description) { return Json::object().set("type", "number").set("description", description); }
Json text(const char* description) { return Json::object().set("type", "string").set("description", description); }
Json partThere() { return Json::object().set("type", "string").set("description", "The part's id from cunductor_notes (m-...)."); }

} // namespace

Json partCopy()
{
    Json p = Json::object();
    p.set("kind", kindProperty("part.copy").set("description", "Copies a MIDI part, once or several times in a row."));
    p.set("part", partProperty());
    p.set("bar", whole("The bar the copy starts at. Left out: right after the original."));
    p.set("beat", number("The beat of that bar, from 1. Default 1."));
    p.set("times", whole("How many copies, one right after the other, 1 to 64. Default 1."));
    p.set("shared", Json::object().set("type", "boolean").set("description", "true = shared copies: a change in one shows in all of them. They stay on the track of the part, behind it, and keep its name. Default false."));
    p.set("track", trackProperty().set("description", "Another track with MIDI parts for the copy: an id (t-...) or the \"as\" of an earlier track.create. Left out: the same track."));
    p.set("name", text("The name of the copies, up to 100 characters. Left out: that of the original."));
    p.set("as", asProperty("$chorus").set("description", "A name later steps of this task can use for the copy, for example \"$chorus\"; with several copies the next ones are \"$chorus-2\", \"$chorus-3\". The user does not see it."));
    return stepObject("Copies a part with its notes and controllers as they are at this step. Every copy is independent, unless \"shared\" is true: changing it (notes.change) leaves the original alone.", std::move(p), { "kind", "part" });
}

Json partMove()
{
    Json p = Json::object();
    p.set("kind", kindProperty("part.move").set("description", "Moves a MIDI part with its notes, or changes its length."));
    p.set("part", partThere());
    p.set("bar", whole("The bar it starts at from now on. Left out: it stays."));
    p.set("beat", number("The beat of that bar, from 1. Default 1."));
    p.set("bars", whole("Its new length in whole bars. Left out: the length stays. Notes behind a new end stay in the part and are silent."));
    return stepObject("Moves one part on its track. To put it on another track, copy it there and delete it.", std::move(p), { "kind", "part" });
}

Json partRename()
{
    Json p = Json::object();
    p.set("kind", kindProperty("part.rename").set("description", "Gives a MIDI part another name."));
    p.set("part", partThere());
    p.set("name", text("The new name, 1 to 100 characters."));
    return stepObject("Renames one part.", std::move(p), { "kind", "part", "name" });
}

Json partMute()
{
    Json p = Json::object();
    p.set("kind", kindProperty("part.mute").set("description", "Mutes or unmutes a MIDI part."));
    p.set("part", partProperty());
    p.set("mute", Json::object().set("type", "boolean").set("description", "true = muted."));
    return stepObject("Mutes one part, not its track (that is mix.set).", std::move(p), { "kind", "part", "mute" });
}

Json partDelete()
{
    Json p = Json::object();
    p.set("kind", kindProperty("part.delete").set("description", "Deletes a MIDI part with its notes."));
    p.set("part", partThere());
    return stepObject("Deletes one part. Once something else was changed in Cubase, Put back brings it back as a copy with another id.", std::move(p), { "kind", "part" });
}

Json partSplit()
{
    Json p = Json::object();
    p.set("kind", kindProperty("part.split").set("description", "Cuts a MIDI part in two."));
    p.set("part", partProperty());
    p.set("bar", whole("The bar it is cut at."));
    p.set("beat", number("The beat of that bar, from 1. Default 1."));
    p.set("as", asProperty("$tail").set("description", "A name later steps of this task can use for the second half, for example \"$tail\"."));
    return stepObject("In later steps \"part\" means the first half and \"as\" the second one. The answer gives new ids: \"id\" is the second half, \"first\" the first one; the id from before is over. "
                      "Split before you write or change notes of the part in the same task. To take a piece out, split twice, delete the middle, then part.move and part.glue. Only Undo in Cubase takes it back.",
                      std::move(p), { "kind", "part", "bar" });
}

Json partGlue()
{
    Json p = Json::object();
    p.set("kind", kindProperty("part.glue").set("description", "Makes one MIDI part out of several of one track, also over gaps."));
    p.set("parts", Json::object().set("type", "array").set("items", partProperty()).set("minItems", 2).set("maxItems", 64).set("description", "The parts, 2 to 64, in any order."));
    p.set("as", asProperty("$verse").set("description", "A name later steps of this task can use for the whole, for example \"$verse\". The first part from the left means it too."));
    return stepObject("The whole has the name and the colour of the first part from the left, and a new id. Notes outside the borders of their part, which are silent, are lost. Only Undo in Cubase takes it back.",
                      std::move(p), { "kind", "parts" });
}

} // namespace cunductor::helper::steps
