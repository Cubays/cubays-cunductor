#include "cunductor/context_message.h"
#include "cunductor/host.h"
#include "list.h"

namespace cunductor::requests {

Work hello(const Request&)
{
    return inOneTurn(Reply::good(toJson(HelloMessage{ host::projectName() })));
}

} // namespace cunductor::requests
