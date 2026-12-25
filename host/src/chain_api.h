// The core service cubays.exp.chain, for the files on slots, sends and what is in them only. UI thread.
#pragma once
#include <cubays/service_chain.h>

#include "cunductor/chain.h"
#include "cunductor/routing.h"

namespace cunductor::host {

extern const CuChainApi* C;             // NULL = not on this build, see chainMissing()

ChainWritten chainWritten(int status);  // the device is left at 0
std::vector<InstalledPlugin> pluginsOf(const std::string& words, uint32_t kind);     // a CuChainKind
Destination destinationFrom(const CuChainDest& d);

} // namespace cunductor::host
