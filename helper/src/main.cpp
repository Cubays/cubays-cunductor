// cunductor-mcp.exe: started by an MCP client, speaks MCP on stdin / stdout.
#include "start_way.h"
#include "cunductor/helper.h"

int main()
{
    const HANDLE in = GetStdHandle(STD_INPUT_HANDLE), out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (cunductor::helper::openedByHand(in, out)) {
        cunductor::helper::tellByHand();
        return 0;
    }
    cunductor::helper::leaveOwnWindow();
    int rc = cunductor::helper::run(in, out);
    // Ends threads that may still wait for a Cubase that does not answer: the client is gone.
    TerminateProcess(GetCurrentProcess(), (UINT)rc);
    return rc;
}
