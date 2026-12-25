#pragma once
#include <windows.h>

namespace cunductor::helper {

// Serves one MCP client over the two streams until the input ends. Returns the exit code.
int run(HANDLE in, HANDLE out);

} // namespace cunductor::helper
