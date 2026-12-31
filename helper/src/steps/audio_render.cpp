// audio.render: a range of the song into a WAV file.
#include "list.h"

namespace cunductor::helper::steps {

Json audioRender()
{
    Json p = Json::object();
    p.set("kind", kindProperty("audio.render").set("description", "Renders bars into a new stereo WAV file."));
    p.set("from_bar", Json::object().set("type", "integer").set("description", "The first bar."));
    p.set("to_bar", Json::object().set("type", "integer").set("description", "The last bar, included."));
    p.set("tracks", Json::object().set("type", "array").set("items", Json::object().set("type", "string"))
                        .set("description", "Only these tracks: ids (t-...) or the \"as\" of an earlier step. Left out: the whole mix."));
    p.set("file", Json::object().set("type", "string").set("description", "The whole path of a new .wav file. If omitted, the WAV stays in Audio/Cunductor in the project folder. Use cunductor_listen for temporary analysis or comparison."));
    return stepObject("One file of what is heard together; for a file of each track take audio.export. Changes nothing in the project, but Cubase stops and does not answer until it is done. The answer has the file's path, length, and peak and RMS level. "
                      "Chosen tracks sound as in the mix: with what they send to FX tracks, and through Stereo Out with its plug-ins. "
                      "Example: {\"kind\":\"audio.render\",\"from_bar\":9,\"to_bar\":16}",
                      std::move(p), { "kind", "from_bar", "to_bar" });
}

} // namespace cunductor::helper::steps
