// sampler.set: the sound of a Sampler Track and what is set on it.
#include "list.h"

namespace cunductor::helper::steps {

Json samplerSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("sampler.set").set("description", "Gives a Sampler Track its sound, and sets its Sampler Control. A Sampler Track plays one sound file at the pitches of its MIDI notes."));
    p.set("track", trackProperty());
    p.set("file", Json::object().set("type", "string").set("description", "The sound: the whole path of a WAV or AIFF file on this computer. Temporary Cunductor renders are copied into the project's Audio folder first. All other files stay where they are. A new sound puts all values back to how Cubase gives them to a new one."));
    p.set("event", Json::object().set("type", "string").set("description", "Instead of \"file\", a sound that is in the project already: the id of an audio event (a-..., from cunductor_audio). The track gets its file, with \"Sample Start\" and \"Sample End\" around the piece the event plays. For a sound "
          "of the Pool that is on no track, give its \"file\"."));
    p.set("values", Json::object().set("type", "array").set("items", Json::object().set("type", "array").set("items", Json::object().set("type", "string")).set("minItems", 2).set("maxItems", 2))
          .set("description", "What to set, each [name, value]: [[\"Release\", \"200 ms\"], [\"Cutoff\", \"8 kHz\"]]. What is left out stays, or is as on a new sound. "
               "Pitch: \"Root Key\" (the note at which the file sounds as it is, \"C3\" on a new sound; C3 is MIDI note 60), \"Octave\", \"Coarse\" (semitones), \"Fine\" (cents), \"Fixed Pitch\" (\"On\": every note plays it as it is), \"Key Low\" and \"Key High\" (the keys that play it, C0 to C6 on a new sound). "
               "Sound: \"Trigger Mode\" (\"Normal\" stops with the note, \"One-Shot\" plays to the end, for drums; \"Reverse\", \"Reverse One-Shot\"), \"Sample Start\" and \"Sample End\" (\"25 %\" or \"0.5 s\"), \"Fade In\", \"Fade Out\", \"Gain\", \"Loop Mode\" (\"No Loop\", \"Continuous\", \"Alternate\", \"Once\", \"Until Release\", \"Alternate Until Release\") with \"Loop Start\", \"Loop End\", \"Loop Crossfade\". "
               "Filter: \"Cutoff\", \"Reso\", \"Filter Type\", \"Filter Shape\" (\"LP24\", \"HP12\" ...); any of them switches \"Filter\" on. "
               "Volume: \"Attack\", \"Decay\", \"Sustain\" (percent), \"Release\", \"Volume\" (dB), \"Pan\" (\"L40\"), \"Envelope Mode\". Voices: \"Polyphony\", \"Mono\". Times need their unit."));
    return stepObject("Put the sound and its values into one step. A clap as an instrument on beats 2 and 4 is one task: {\"kind\":\"track.create\",\"type\":\"sampler\",\"name\":\"Clap\",\"as\":\"$clap\"}, "
                      "{\"kind\":\"sampler.set\",\"track\":\"$clap\",\"file\":\"D:/Drums/clap.wav\",\"values\":[[\"Trigger Mode\",\"One-Shot\"]]}, "
                      "{\"kind\":\"part.create\",\"track\":\"$clap\",\"bar\":1,\"bars\":1,\"as\":\"$beat\"}, {\"kind\":\"notes.write\",\"part\":\"$beat\",\"notes\":[[60,1,2,0.25,100],[60,1,4,0.25,100]]}. "
                      "Filter and pitch envelopes, slices and AudioWarp of the Sampler Control cannot be set.", std::move(p), { "kind", "track" });
}

} // namespace cunductor::helper::steps
