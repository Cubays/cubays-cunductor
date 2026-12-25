// Where a send or the output of one track can go, asked for before a step needs it.
#pragma once
#include "cunductor/json.h"
#include "list.h"

namespace cunductor::requests {

//   args {"what":"destinations","track":"t-..","of":"send","words":"..","first":1,"max":100}     "of": "send" (left out) or "output"
Reply destinationsOf(const Json& args);

} // namespace cunductor::requests
