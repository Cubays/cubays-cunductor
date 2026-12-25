// Cunductor: the entry points. They start the pieces, connect them and stop them again; nothing else lives here.
//   link   the pipe to cunductor-mcp.exe      host   every call into Cubays      requests   what the mod answers
#include <cubays/cubays.h>

#include "cunductor/host.h"
#include "cunductor/link.h"
#include "cunductor/render_folder.h"
#include "cunductor/requests.h"

namespace {

const CuHost* H = nullptr;

void teardown()
{
    cunductor::link::stop();        // first: its threads post work and log through the host
    cunductor::requests::stop();
    cunductor::host::stop();
}

} // namespace

extern "C" CU_EXPORT int CubaysModMain(const CuHost* h)
{
    if (!h || h->apiVersion < 1 || !CU_HOST_HAS_FN(h, log)) return 1;
    H = h;

    std::string why = cunductor::host::start(H);
    if (why.empty()) {
        cunductor::requests::start();
        cunductor::host::removeOldRenders();
        cunductor::link::Setup setup;
        setup.post = cunductor::host::postToUi;
        setup.log = cunductor::host::log;
        setup.handle = cunductor::requests::answer;
        setup.refuse = [](const cunductor::Request&) { return cunductor::host::sharingKnownOff() ? cunductor::code::sharingOff : nullptr; };
        why = cunductor::link::start(std::move(setup));
    }
    if (!why.empty()) {
        H->log(H, CU_LOG_ERROR, "not started: %s", why.c_str());
        teardown();
        return 1;
    }
    H->log(H, CU_LOG_INFO, "started, sharing is %s", cunductor::host::sharing() ? "on" : "off");
    return 0;
}

extern "C" CU_EXPORT void CubaysModExit(void)
{
    if (!H) return;
    teardown();
    H->log(H, CU_LOG_INFO, "stopped");
}
