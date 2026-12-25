// bars.insert, bars.remove, bars.copy: a stretch of the song with all that lies in it.
#include "list.h"

namespace cunductor::helper::steps {
namespace {

Json whole(const char* description) { return Json::object().set("type", "integer").set("description", description); }
Json tracks()
{
    return Json::object().set("type", "array").set("items", Json::object().set("type", "string")).set("minItems", 1).set("description",
           "Only these tracks (t-...; a folder is all that is in it), with their automation: tempo, time signatures, markers and chords stay. Left out: the whole song with all of that.");
}
constexpr char kAlone[] = "The only step of its task. With the whole song, locked and frozen tracks stay as they are, see \"locked_and_left_alone\" in the answer. "
                          "Afterwards read again: bar numbers behind the place and the ids of parts and events that were cut are others. "
                          "Curves go along exactly as they are; \"curves_jump\" in the answer names those that jump where bars now meet, with the value on both sides. "
                          "Only Undo in Cubase takes it back.";

} // namespace

Json barsInsert()
{
    Json p = Json::object();
    p.set("kind", kindProperty("bars.insert").set("description", "Puts empty bars into the song; everything behind them moves back."));
    p.set("bar", whole("The first new bar: what is in this bar now comes right behind the new ones."));
    p.set("bars", whole("How many, 1 to 999. They have the time signature and the tempo that hold before the place."));
    p.set("tracks", tracks());
    return stepObject(kAlone, std::move(p), { "kind", "bar", "bars" });
}

Json barsRemove()
{
    Json p = Json::object();
    p.set("kind", kindProperty("bars.remove").set("description", "Takes bars out of the song with everything in them; what is behind them moves up."));
    p.set("from_bar", whole("The first bar that goes."));
    p.set("to_bar", whole("The last bar that goes. Left out: only from_bar."));
    p.set("tracks", tracks());
    return stepObject(kAlone, std::move(p), { "kind", "from_bar" });
}

Json barsCopy()
{
    Json p = Json::object();
    p.set("kind", kindProperty("bars.copy").set("description", "Copies bars with everything in them to another place, for example the chorus once more at the end."));
    p.set("from_bar", whole("The first bar that is copied."));
    p.set("to_bar", whole("The last one. Left out: only from_bar."));
    p.set("bar", whole("The bar the copy starts at."));
    p.set("over", Json::object().set("type", "boolean").set("description", "false = what is there moves back and makes room; true = it stays and the copy lies on top of it. Default false."));
    p.set("tracks", tracks());
    return stepObject(kAlone, std::move(p), { "kind", "from_bar", "bar" });
}

} // namespace cunductor::helper::steps
