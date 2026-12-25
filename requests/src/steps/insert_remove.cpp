// {"kind":"insert.remove","plugin":"p-.."}
#include "chain_step.h"
#include "list.h"
#include "slot_step.h"

namespace cunductor::requests {

MadeStep insertRemove(const Json& args, TaskDraft& draft)
{
    if (args["plugin"].str().empty()) return noStep("bad_step", "It needs \"plugin\".");
    if (const std::string why = cannotChain(); !why.empty()) return noStep("unavailable", why);
    const InsertMeant old = insertMeant(args["plugin"].str(), draft);
    if (!old.plug) return noStep(old.reason, old.why);
    if (auto no = afterMove(old.plug->track, draft)) return std::move(*no);
    markTakenOut(old.plug->device, draft);
    draft.touches(old.plug->track);
    return { slotStep({ std::make_shared<Plug>(Plug{ old.plug->track, old.plug->slot }), old.now, nullptr }), {}, {}, {}, {}, {}, {} };
}

} // namespace cunductor::requests
