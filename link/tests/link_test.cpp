// The pipe server on a pipe of its own, with a stand-in for Cubase's UI thread that runs posted work, delays it or drops it.
#include "cunductor/link.h"

#include <windows.h>
#include <aclapi.h>
#include <sddl.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

using namespace cunductor;

static std::atomic<int> checks{ 0 }, failures{ 0 };
#define CHECK(x) (++checks, (x) ? 0 : (++failures, printf("FAILED %s:%d  %s\n", __FILE__, __LINE__, #x)))

struct FakeUi {
    std::mutex mutex;
    std::deque<std::pair<void (*)(void*), void*>> work;
    int posted = 0;
    void post(void (*fn)(void*), void* ctx) { std::lock_guard l(mutex); work.push_back({ fn, ctx }); ++posted; }
    int run()
    {
        std::deque<std::pair<void (*)(void*), void*>> now;
        { std::lock_guard l(mutex); now.swap(work); }
        for (auto& w : now) w.first(w.second);
        return (int)now.size();
    }
    int postedCount() { std::lock_guard l(mutex); return posted; }
    void waitPosted(int n) { for (int i = 0; i < 500 && postedCount() < n; ++i) Sleep(5); }
};

static std::wstring g_pipe;
static thread_local DWORD t_error = 0;

// "" when the pipe is not there or ended without a line.
static std::string ask(const std::string& bytes)
{
    HANDLE h = INVALID_HANDLE_VALUE;
    for (int i = 0; i < 200 && h == INVALID_HANDLE_VALUE; ++i) {
        h = CreateFileW(g_pipe.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE && (t_error = GetLastError()) != ERROR_PIPE_BUSY) return {};
        if (h == INVALID_HANDLE_VALUE) Sleep(5);
    }
    DWORD n = 0;
    WriteFile(h, bytes.data(), (DWORD)bytes.size(), &n, nullptr);
    std::string out;
    char buf[8192];
    while (out.find('\n') == std::string::npos && ReadFile(h, buf, sizeof buf, &n, nullptr) && n) {
        out.append(buf, n);
        Sleep(20);      // the server has closed its end by now: the rest must still arrive
    }
    CloseHandle(h);
    return out;
}

static std::string ask(const char* op, int waitMs)
{
    Request r;
    r.op = op;
    r.waitMs = waitMs;
    std::string line = ask(encode(r));
    Reply p;
    if (line.empty()) return "(nothing)";
    if (std::string why = decode(line, p); !why.empty()) return why;
    return p.ok ? p.result.dump().substr(0, 40) : p.code;
}

static void onlyThisUser()
{
    HANDLE h = CreateFileW(g_pipe.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(h != INVALID_HANDLE_VALUE);
    PACL dacl = nullptr;
    PSECURITY_DESCRIPTOR sd = nullptr;
    CHECK(GetSecurityInfo(h, SE_KERNEL_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &dacl, nullptr, &sd) == 0);
    CHECK(dacl && dacl->AceCount == 1);
    HANDLE token = nullptr;
    OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token);
    BYTE user[256];
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, user, sizeof user, &size);
    CloseHandle(token);
    ACCESS_ALLOWED_ACE* ace = nullptr;
    if (dacl && GetAce(dacl, 0, (void**)&ace))
        CHECK(EqualSid(&ace->SidStart, reinterpret_cast<TOKEN_USER*>(user)->User.Sid));
    LocalFree(sd);
    CloseHandle(h);
}

int main()
{
    g_pipe = pipeName(GetCurrentProcessId()) + L"-test";
    std::mutex logMutex;
    std::vector<std::string> logged;
    FakeUi ui;
    DWORD uiThread = GetCurrentThreadId();
    link::Setup setup;
    setup.pipe = g_pipe;
    setup.post = [&](void (*fn)(void*), void* ctx) { ui.post(fn, ctx); };
    setup.log = [&](const std::string& s) { std::lock_guard l(logMutex); logged.push_back(s); };
    using Clock = std::chrono::steady_clock;
    std::atomic<int> turns{ 0 }, handled{ 0 };
    Clock::duration spun{};                                     // inside "spin", on the UI thread
    setup.refuse = [](const Request& r) -> const char* { return r.op == "refused" ? code::sharingOff : nullptr; };
    setup.handle = [&](const Request& r) -> Work {
        CHECK(GetCurrentThreadId() == uiThread);
        if (r.op == "slow") Sleep(300);
        if (r.op == "spin") {
            const auto from = Clock::now();
            Sleep(10);
            spun += Clock::now() - from;
        }
        ++handled;
        if (r.op == "turns" || r.op == "endless")
            return [&turns, endless = r.op == "endless", n = 0]() mutable -> std::optional<Reply> {
                ++turns;
                if (endless || ++n < 5) return std::nullopt;
                return Reply::good(Json(n));
            };
        if (r.op == "throw later")
            return [n = 0]() mutable -> std::optional<Reply> {
                if (n++) throw std::runtime_error("x");
                return std::nullopt;
            };
        if (r.op == "throw") throw std::runtime_error("x");
        if (r.op == "big") return inOneTurn(Reply::good(Json(std::string(300 * 1024, 'x'))));
        if (r.op == "huge") return inOneTurn(Reply::good(Json(std::string(2 * kMaxReplyLine, 'x'))));
        return inOneTurn(Reply::good(Json(r.op)));
    };
    link::stop();                                               // never started: nothing happens
    CHECK(link::start(setup).empty());
    CHECK(!link::start(setup).empty());
    onlyThisUser();

    // Answered on the UI thread, several clients at once, each with its own answer.
    {
        std::atomic<int> left{ 20 };
        std::vector<std::thread> clients;
        for (int i = 0; i < 20; ++i)
            clients.emplace_back([&, i] {
                std::string op = "op" + std::to_string(i);
                std::string got = ask(op.c_str(), 5000);
                CHECK(got == "\"" + op + "\"");
                if (got != "\"" + op + "\"") printf("  got: %s, last error %lu\n", got.c_str(), t_error);
                --left;
            });
        while (left > 0) { ui.run(); Sleep(1); }
        for (auto& c : clients) c.join();
    }
    auto withUi = [&](auto call) {
        std::string out;
        std::atomic<bool> done{ false };
        std::thread t([&] { out = call(); done = true; });
        while (!done) { ui.run(); Sleep(1); }
        t.join();
        return out;
    };
    CHECK(withUi([] { return ask("throw", 5000); }) == code::failed);
    CHECK(withUi([] { return ask("big", 5000); }).size() == 40);
    CHECK(withUi([] { return ask("huge", 5000); }) == code::failed);
    CHECK(withUi([] { return ask(std::string("hello?\n")); }).find(code::badRequest) != std::string::npos);
    CHECK(withUi([] { return ask(std::string(kMaxRequestLine + 10, 'x') + "\n"); }).find(code::badRequest) != std::string::npos);

    // Work that takes several UI turns, never two in one round of the UI thread; and one that never ends.
    int rounds = ui.postedCount();
    CHECK(withUi([] { return ask("turns", 5000); }) == "5" && turns == 5 && ui.postedCount() - rounds == 5);
    CHECK(withUi([] { return ask("throw later", 5000); }) == code::failed);
    const std::string never = withUi([] { return ask("endless", 200); });
    CHECK(never == code::busy || never == code::started);       // started: the time ran out in the middle of a turn
    turns = 0;
    for (int i = 0; i < 20; ++i) { ui.run(); Sleep(5); }
    CHECK(turns <= 1);

    // Refused without a UI turn. Out of time while the handler runs: that is not "nothing happened".
    rounds = ui.postedCount();
    CHECK(ask("refused", 5000) == code::sharingOff && ui.postedCount() == rounds);
    CHECK(withUi([] { return ask("slow", 100); }) == code::started);

    // A client that left before its turn: its request does not run.
    handled = 0;
    {
        HANDLE h = CreateFileW(g_pipe.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        Request r;
        r.op = "left";
        const std::string line = encode(r);
        DWORD n = 0;
        rounds = ui.postedCount();
        WriteFile(h, line.data(), (DWORD)line.size(), &n, nullptr);
        ui.waitPosted(rounds + 1);
        CloseHandle(h);
        Sleep(20);
        ui.run();
        CHECK(handled == 0 && withUi([] { return ask("next", 5000); }) == "\"next\"" && handled == 1);
    }

    // Four clients in a loop, and a UI thread that, like Cubays, runs posted work until none is left: it gets out again at once
    // and keeps at least about half of its time.
    {
        std::atomic<bool> end{ false };
        std::vector<std::thread> clients;
        for (int i = 0; i < 4; ++i)
            clients.emplace_back([&] { while (!end) ask("spin", 3000); });
        int most = 0;
        spun = {};
        const auto from = Clock::now();
        while (Clock::now() - from < std::chrono::seconds(1)) {
            const int before = handled;
            while (ui.run()) {}
            most = std::max(most, handled - before);
            Sleep(0);           // no rest of its own: what it keeps is what the pause leaves it
        }
        const int percent = (int)(100 * spun / (Clock::now() - from));
        end = true;
        std::atomic<bool> joined{ false };
        std::thread j([&] { for (auto& c : clients) c.join(); joined = true; });
        while (!joined) { ui.run(); Sleep(1); }
        j.join();
        CHECK(most <= 4);       // one is posted at a time; more only when this thread was held up in between
        CHECK(percent < 60);
        if (percent >= 60) printf("  %d %%\n", percent);
    }

    // A UI thread that does not come round: busy after the wait, and the late turn does nothing.
    ULONGLONG t0 = GetTickCount64();
    CHECK(ask("late", 200) == code::busy);
    CHECK(GetTickCount64() - t0 < 1500);
    CHECK(ui.run() == 1);

    // Stopping while requests wait and the posted work never runs: each client is told, quickly. A connected client that has
    // not sent anything does not hold it up.
    int before = ui.postedCount();
    std::string a, b;
    std::thread c1([&] { a = ask("one", 8000); });
    std::thread c2([&] { b = ask("two", 8000); });          // waits behind the first one
    HANDLE silent = CreateFileW(g_pipe.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    ui.waitPosted(before + 1);
    Sleep(50);
    t0 = GetTickCount64();
    link::stop();
    CHECK(GetTickCount64() - t0 < 500);
    c1.join();
    c2.join();
    CloseHandle(silent);
    CHECK(a == code::stopping && b == code::stopping);
    CHECK(ask("gone", 100) == "(nothing)");
    CHECK(!logged.empty() && logged.back().find("told so") != std::string::npos);

    // Stopping between two turns.
    ui.work.clear();
    CHECK(link::start(setup).empty());
    turns = 0;
    std::thread c3([&] { a = ask("endless", 8000); });
    while (turns < 3) { ui.run(); Sleep(1); }
    link::stop();
    c3.join();
    CHECK(a == code::stopping);

    // The next load of the mod opens the same name again. The dropped work of the first one is discarded, as the core does.
    ui.work.clear();
    CHECK(link::start(setup).empty());
    CHECK(withUi([] { return ask("again", 5000); }) == "\"again\"");
    link::stop();
    link::stop();

    printf("link: %d checks, %d failed\n", checks.load(), failures.load());
    return failures ? 1 : 0;
}
