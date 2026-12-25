// side_chain.set: which tracks key a plug-in.
#include "list.h"

namespace cunductor::helper::steps {

Json sideChainSet()
{
    Json p = Json::object();
    p.set("kind", kindProperty("side_chain.set").set("description", "Lets tracks key a plug-in through its side-chain, for example the kick a compressor on the bass."));
    p.set("plugin", Json::object().set("type", "string").set("description", "The id (p-...) of the plug-in that listens, an insert, an instrument or a modulator. \"side_chains\" in cunductor_channel has those of a track that can."));
    p.set("from", Json::object().set("type", "array").set("items", trackProperty()).set("description", "The tracks that go in. This is the whole list: one that goes in now by a send and is not in it does not any more."));
    p.set("level", Json::object().set("type", "string").set("description", "How loud they go in, \"-6 dB\". Left out: 0 dB, and one that goes in already stays as it is."));
    p.set("pre", Json::object().set("type", "boolean").set("description", "true = before the fader of the track, so that its volume does not change how much it keys."));
    p.set("on", Json::object().set("type", "boolean").set("description", "false, without \"from\": nothing goes in any more and the side-chain is off."));
    return stepObject("Does all of it: the switch of the side-chain and a send of each track. {\"kind\":\"side_chain.set\",\"plugin\":\"p-7\",\"from\":[\"t-2\"]}. How strongly the plug-in answers is set in the plug-in itself, with parameter.set. "
                      "A plug-in that is still to be loaded: insert.add first, this in a second task.", std::move(p), { "kind", "plugin" });
}

} // namespace cunductor::helper::steps
