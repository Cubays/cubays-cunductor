// audio.import: an audio file onto an audio track, a new one or one that is there.
#include "list.h"

namespace cunductor::helper::steps {

Json audioImport()
{
    Json p = Json::object();
    p.set("kind", kindProperty("audio.import").set("description", "Puts an audio file onto a new audio track, or onto the audio track it names."));
    p.set("file", Json::object().set("type", "string").set("description", "The whole path of a WAV or AIFF file on this computer."));
    p.set("bar", Json::object().set("type", "integer").set("description", "The bar it starts at."));
    p.set("track", Json::object().set("type", "string").set("description", "The audio track it goes onto: an id from cunductor_project, or \"$name\" of a track an earlier step makes. Left out: a new one."));
    p.set("name", Json::object().set("type", "string").set("description", "The new track's name, only without \"track\". Left out: the file's name."));
    p.set("musical_mode", Json::object().set("type", "boolean").set("description",
        "false = it keeps its own length and sound: a single hit, an effect, a voice. true = Cubase stretches it to the tempo of the project and it follows later changes: a loop. "
        "Left out: a file that calls itself a one-shot keeps its length, any other one is treated as by hand: a file with a loop label follows the tempo."));
    p.set("as", asProperty("$kick").set("description", "A name later steps of this task can use for the track: $ and letters or digits."));
    p.set("event_as", asProperty("$hit").set("description", "The same for the audio event on it, for audio.copy, audio.process and the others. How long it is in the project they know only with \"musical_mode\": false: else cutting, trimming, stretching or repeating it takes a second task."));
    return stepObject("The answer has the track in \"id\", the new audio event in \"event\", its length in the project in \"seconds\", in \"bpm\" what Cubase takes for the tempo of a file in Musical Mode, and in \"file\" the file Cubase uses from now on: this one, or with \"copied\": true a copy in the project folder, as the user's preferences have it. "
                      "A crash at bar 17, and reversed before it: {\"kind\":\"audio.import\",\"file\":\"D:/Drums/crash.wav\",\"bar\":17,\"musical_mode\":false,\"event_as\":\"$crash\"}, {\"kind\":\"audio.copy\",\"event\":\"$crash\",\"bar\":16,\"as\":\"$before\"}, {\"kind\":\"audio.process\",\"events\":[\"$before\"],\"processes\":[{\"do\":\"reverse\"}]}",
                      std::move(p), { "kind", "file", "bar" });
}

} // namespace cunductor::helper::steps
