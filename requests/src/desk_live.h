// The desk of the running mod, joined to Cubase and to the panel.
#pragma once
#include "changes_watch.h"
#include "desk.h"

namespace cunductor::requests {

Desk* liveDesk();                   // NULL before start() and after stop()
ChangeWatch* liveChanges();         // the same

} // namespace cunductor::requests
