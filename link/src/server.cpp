#include "cunductor/link.h"

#include <windows.h>

#include <atomic>
#include <exception>
#include <memory>
#include <system_error>
#include <thread>
#include <vector>

#include "cunductor/frame.h"
#include "pipe.h"
#include "ui_turns.h"

namespace cunductor::link {
namespace {

constexpr int kThreads = 4;                 // clients served at the same moment; more wait in line
constexpr DWORD kReadMs = 2000;             // a client sends its request right after it connected
constexpr DWORD kWriteMs = 2000;
constexpr DWORD kLastWordsMs = 100;

struct Server {
    Setup setup;
    HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    UiTurns turns;
    std::vector<std::thread> threads;
    std::atomic<int> toldStopping{ 0 };
    ~Server() { if (stop) CloseHandle(stop); }
};

// A plain pointer: when Cubase ends without calling CubaysModExit, no destructor runs into threads the system has ended.
Server* g_server = nullptr;

Reply answer(Server& s, Pipe& pipe)
{
    LineReader reader(kMaxRequestLine);
    std::string line, bytes;
    const ULONGLONG deadline = GetTickCount64() + kReadMs;
    LineReader::Result got;
    while ((got = reader.next(line)) == LineReader::Result::NeedMore) {
        Pipe::Result r = pipe.read(bytes, deadline);
        if (r == Pipe::Result::Stopped) return Reply::refused(code::stopping);
        if (r != Pipe::Result::Ok) return Reply::refused(code::badRequest);
        reader.feed(bytes);
    }
    Request request;
    if (got == LineReader::Result::TooLong) return Reply::refused(code::badRequest);
    if (std::string why = decode(line, request); !why.empty()) return Reply::refused(why.c_str());
    request.process = pipe.client();
    if (s.setup.refuse)
        if (const char* why = s.setup.refuse(request)) return Reply::refused(why);
    return s.turns.run(request, [&pipe] { return pipe.clientGone(); });
}

void serve(Server& s, Pipe& pipe)
{
    Reply reply = answer(s, pipe);
    bool stopping = reply.code == code::stopping;
    std::string out = encode(reply);
    if (out.size() > kMaxReplyLine) out = encode(Reply::refused(code::failed));
    pipe.write(out, GetTickCount64() + (stopping ? kLastWordsMs : kWriteMs), !stopping);
    if (stopping) ++s.toldStopping;
}

std::unique_ptr<Pipe> open(Server& s)
{
    auto pipe = std::make_unique<Pipe>(s.stop);
    DWORD e = pipe->create(s.setup.pipe, false);
    if (!e) return pipe;
    s.setup.log("pipe: could not open another connection (error " + std::to_string(e) + ")");
    return nullptr;
}

void work(Server& s, std::unique_ptr<Pipe> pipe)
{
    while (WaitForSingleObject(s.stop, 0) != WAIT_OBJECT_0) {
        try {
            if (!pipe) {
                WaitForSingleObject(s.stop, 1000);
                pipe = open(s);
                continue;
            }
            Pipe::Result r = pipe->accept();
            if (r == Pipe::Result::Stopped) return;
            if (r == Pipe::Result::Ok) serve(s, *pipe);
        } catch (const std::exception&) {       // out of memory: that request is lost, the thread goes on
            WaitForSingleObject(s.stop, 100);
        }
        // The next connection opens before this one closes: with all threads between the two at the same moment the name
        // would be gone, and a client would take that for a Cubase without Cunductor.
        std::unique_ptr<Pipe> next;
        try {
            next = open(s);
        } catch (const std::exception&) {
        }
        pipe = std::move(next);
    }
}

} // namespace

std::string start(Setup setup)
{
    if (g_server) return "the pipe is already open";
    auto s = std::make_unique<Server>();
    if (!s->stop) return "no event for the pipe threads";
    s->setup = std::move(setup);
    if (s->setup.pipe.empty()) s->setup.pipe = pipeName(GetCurrentProcessId());
    s->turns.open(s->setup.post, s->setup.handle, s->stop);

    std::vector<std::unique_ptr<Pipe>> pipes;
    for (int i = 0; i < kThreads; ++i) {
        pipes.push_back(std::make_unique<Pipe>(s->stop));
        if (DWORD e = pipes.back()->create(s->setup.pipe, i == 0)) return "the pipe could not be opened (error " + std::to_string(e) + ")";
    }
    g_server = s.release();
    try {
        for (auto& p : pipes) g_server->threads.emplace_back(work, std::ref(*g_server), std::move(p));
    } catch (const std::system_error&) {
        stop();
        return "a pipe thread could not be started";
    }
    return {};
}

void stop()
{
    Server* s = g_server;
    if (!s) return;
    g_server = nullptr;
    SetEvent(s->stop);
    for (std::thread& t : s->threads) t.join();
    if (int n = s->toldStopping) s->setup.log("pipe: closed, " + std::to_string(n) + " waiting request(s) told so");
    delete s;
}

} // namespace cunductor::link
