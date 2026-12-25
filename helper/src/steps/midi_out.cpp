// midi_out.set: where a MIDI track plays.
#include "list.h"

namespace cunductor::helper::steps {

Json midiOutSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("midi_out.set").set("description", "Sets where a MIDI track plays: its MIDI output, its MIDI channel, or both. An instrument track has no MIDI output, it plays its own instrument."));
    p.set("track", trackProperty());
    p.set("to", Json::object().set("type", "string").set("description", "The output's name as Cubase lists it (\"midi_out\" in cunductor_project), or \"none\". If you do not know the name, send the instrument's: the refusal lists all names in \"choices\". Left out: as it is."));
    p.set("channel", Json::object().set("description", "1 to 16, or \"any\" (every note keeps its own). Left out: as it is."));
    return stepObject("Sets the output of one MIDI track, for example to play another instrument on channel 2: {\"kind\":\"midi_out.set\",\"track\":\"t-7\",\"to\":\"02. Serum 2 - Event Input\",\"channel\":2}. "
                      "This is not the track's audio output (output.set).", std::move(p), { "kind", "track" });
}

} // namespace cunductor::helper::steps
