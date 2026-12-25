// track.create: a new, empty track of any kind.
#include "list.h"

namespace cunductor::helper::steps {

Json trackCreate()
{
    Json types = Json::array(), widths = Json::array();
    for (const char* t : { "instrument", "midi", "audio", "sampler", "group", "fx", "vca", "folder" }) types.push(t);
    for (const char* w : { "mono", "stereo", "5.1" }) widths.push(w);
    Json p = Json::object();
    p.set("kind", kindProperty("track.create").set("description", "Makes a new track. Later steps of the same task can use it right away, by its \"as\"."));
    p.set("type", Json::object().set("type", "string").set("enum", std::move(types)).set("description",
          "\"instrument\": plays an instrument of its own. It comes without one, so give it one with instrument.set in the same task. \"midi\": plays an instrument or device it is connected to with midi_out.set. "
          "\"audio\": for recordings and audio files; audio.import makes one by itself unless it is given one. \"sampler\": plays one sound file at the pitches of its MIDI notes; it comes without a sound, so give it one with sampler.set in the same task. \"fx\": for an effect that several tracks share, such as a reverb or delay: put the effect on it with insert.add and send tracks to it with send.set. "
          "\"group\": a bus that tracks are routed to with output.set, to set their level or put effects on them together. \"folder\": only keeps the list tidy, it carries no sound and has no volume. "
          "\"vca\": one fader for the faders of other channels; it comes without any, and the user has to connect them in the MixConsole."));
    p.set("name", Json::object().set("type", "string").set("description", "The track's name, 1 to 100 characters."));
    p.set("as", asProperty("$bass"));
    p.set("width", Json::object().set("type", "string").set("enum", std::move(widths)).set("description", "Only of an audio track: how many channels it has. Left out: stereo. It cannot be changed later, so take mono for a voice or one microphone."));
    placeProperties(p, "Left out, all three: at the end of the track list, and a group, FX or VCA track in the folder Cubase keeps for its kind, which is mostly right.");
    return stepObject("Makes one track. Its output is the main output: output.set changes that. A reverb on an FX track, and a voice into it, is one task: "
                      "{\"kind\":\"track.create\",\"type\":\"fx\",\"name\":\"Reverb\",\"as\":\"$verb\"}, {\"kind\":\"insert.add\",\"track\":\"$verb\",\"effect\":\"REVerence\"}, "
                      "{\"kind\":\"send.set\",\"track\":\"t-4\",\"to\":\"$verb\",\"level\":\"-12 dB\"}.", std::move(p), { "kind", "type", "name" });
}

} // namespace cunductor::helper::steps
