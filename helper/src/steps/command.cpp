// command.run: one of Cubase's own commands, or a macro of the user.
#include "list.h"

namespace cunductor::helper::steps {

Json commandRun()
{
    Json p = Json::object();
    p.set("kind", kindProperty("command.run").set("description", "Runs one of Cubase's own commands as its key would."));
    p.set("command", Json::object().set("type", "string").set("description", "The \"id\" from cunductor_find with \"what\":\"commands\", for example \"Quantize Category/Quantize\"."));
    return stepObject("For what no other step does. It works on what is selected and on the window in front in Cubase: look at cunductor_context first, and select with cunductor_show if need be; \"Project/Select Track: Add Next\" takes the track below along, for example before \"Project/Folding: Tracks To Folder\". "
                      "Not mixed with other kinds in one task; several commands run in their order. The answer says what was \"selected\", what it \"changed\", or in \"entry\" that it left nothing to put back; \"opened\" names a window it has opened, and while that waits for the user the task waits too; \"focus\" names where a command works that may have done nothing. "
                      "Refused: whatever opens a window or a dialog, opens, saves, closes or exports, quits, or records; Undo and Redo, since cunductor_put_back takes back a round. "
                      "Example: {\"kind\":\"command.run\",\"command\":\"Quantize Category/Quantize\"}",
                      std::move(p), { "kind", "command" });
}

} // namespace cunductor::helper::steps
