// audio.keep: save the exact listening without another pass through the instruments.
#include "list.h"

namespace cunductor::helper::steps {

Json audioKeep()
{
    Json p = Json::object();
    p.set("kind", kindProperty("audio.keep").set("description", "Keeps a listening as a project WAV without rendering again."));
    p.set("listen_id", Json::object().set("type", "string").set("description", "A listen_id from cunductor_listen in this project session. Use the top one for the sum or a track's own id for its stem."));
    return stepObject("Returns the saved WAV path in \"file\" for a later task or a plug-in. Repeating reuses an identical copy. "
                      "Example: {\"kind\":\"audio.keep\",\"listen_id\":\"listen-123456-1\"}",
                      std::move(p), { "kind", "listen_id" });
}

} // namespace cunductor::helper::steps
