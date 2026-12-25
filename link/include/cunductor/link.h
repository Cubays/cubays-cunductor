// The mod's end of the pipe: a few threads that take one request per connection, have it answered on Cubase's UI thread
// and send the reply. Knows nothing about Cubase: what a request does and how work reaches the UI thread is passed in.
#pragma once
#include <functional>
#include <string>

#include "cunductor/messages.h"

namespace cunductor::link {

struct Setup {
    std::wstring pipe;          // empty = the name cunductor-mcp.exe looks for in this process
    // Queues fn(ctx) for the UI thread (CuHost::postToUi). It may never run: nothing here relies on it.
    std::function<void(void (*fn)(void*), void* ctx)> post;
    // Begins one request. Called on the UI thread only, like the work it returns.
    std::function<Work(const Request&)> handle;
    // Any thread, before the UI thread is asked: the code to refuse this request with, NULL = go on. May be empty.
    std::function<const char*(const Request&)> refuse;
    // One line for the log, from any thread.
    std::function<void(const std::string&)> log;
};

// "" when the pipe is open, else why not. Once per load of the mod.
std::string start(Setup setup);

// Ends every thread: requests still waiting are answered with code::stopping, then the threads are joined. Call it on the UI
// thread (no request is being handled then). Takes no longer than a client needs to be told, at most a fraction of a second.
// Safe when start() failed or was never called, and twice.
void stop();

} // namespace cunductor::link
