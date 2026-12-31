// The requests. A new one: its own file here, one line below and one in requests.cpp.
#pragma once
#include "cunductor/messages.h"

namespace cunductor::requests {

Work hello(const Request& r);
Work context(const Request& r);
Work project(const Request& r);
Work plugin(const Request& r);
Work channel(const Request& r);
Work notes(const Request& r);
Work song(const Request& r);
Work audio(const Request& r);
Work find(const Request& r);
Work task(const Request& r);
Work taskStatus(const Request& r);
Work taskStop(const Request& r);
Work done(const Request& r);
Work history(const Request& r);
Work putBack(const Request& r);
Work putBackStatus(const Request& r);
Work editHistory(const Request& r);
Work changes(const Request& r);
Work play(const Request& r);
Work show(const Request& r);
Work listen(const Request& r);
Work hear(const Request& r);
Work meters(const Request& r);

} // namespace cunductor::requests
