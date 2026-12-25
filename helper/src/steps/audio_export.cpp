// audio.export: a WAV file for each track, as Cubase's own Export Audio Mixdown makes them.
#include "list.h"

namespace cunductor::helper::steps {

Json audioExport()
{
    Json p = Json::object();
    p.set("kind", kindProperty("audio.export").set("description", "Exports bars as stems: a WAV file for each track, all from the same start and equally long."));
    p.set("from_bar", Json::object().set("type", "integer").set("description", "The first bar."));
    p.set("to_bar", Json::object().set("type", "integer").set("description", "The last bar, included."));
    p.set("tracks", Json::object().set("type", "array").set("items", Json::object().set("type", "string"))
                        .set("description", "A file for each: ids (t-...) or the \"as\" of an earlier step. Instrument, audio, sampler, group and FX tracks."));
    p.set("mix", Json::object().set("type", "boolean").set("description", "true: the whole mix as one more file, or as the only one without \"tracks\"."));
    p.set("mix_name", Json::object().set("type", "string").set("description", "What the file of the mix is called, without \".wav\". Left out: like the project."));
    p.set("tail_seconds", Json::object().set("type", "number").set("description", "How long it goes on after the last bar, so that reverb can ring out; what the song plays there is in it. Left out: 0."));
    p.set("effects", Json::object().set("type", "string").set("enum", Json::array().push("channel").push("dry").push("groups").push("output"))
                         .set("description", "channel: with the track's own plug-ins, fader and pan. dry: without them. groups: also through its groups and with what it sends to FX tracks. "
                                             "output: also through the output. The last two take a second or more for each track. Left out: channel."));
    p.set("bits", Json::object().set("type", "integer").set("enum", Json::array().push(16).push(24).push(32)).set("description", "32 is floating point. Left out: 24."));
    p.set("sample_rate", Json::object().set("type", "integer").set("description", "Left out: that of the project."));
    p.set("folder", Json::object().set("type", "string").set("description", "The whole path of the folder. Left out: a new one in \"Mixdown\" of the project's folder."));
    return stepObject("Changes nothing in the project, but Cubase stops and does not answer until it is done: about a second and a tenth or more of the length. The files are called like the tracks, and "
                      "none that is there is written over. A track that is muted, or silenced by the solo of another, gives a silent file. The answer has each file with its peak and RMS level. "
                      "Example: {\"kind\":\"audio.export\",\"from_bar\":1,\"to_bar\":32,\"tracks\":[\"t-1\",\"t-2\"],\"tail_seconds\":3}",
                      std::move(p), { "kind", "from_bar", "to_bar" });
}

} // namespace cunductor::helper::steps
