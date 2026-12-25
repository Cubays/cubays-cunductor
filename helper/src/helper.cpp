// The stdio transport: reads lines, answers quick messages at once and runs tools on threads of their own, so a Cubase that does
// not answer holds up neither the other calls nor a cancel.
#include "cunductor/helper.h"

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "cunductor/frame.h"
#include "protocol.h"

namespace cunductor::helper {
namespace {

constexpr size_t kMaxMessage = 1024 * 1024;
constexpr size_t kMaxRunning = 8;
constexpr DWORD kFinishMs = 1000;           // after the input ended: time for running calls to finish

class Session {
public:
    explicit Session(HANDLE out) : out_(out), protocol_(allTools()) {}

    void message(const std::string& line)
    {
        std::string why;
        auto m = Json::parse(line, &why);
        if (!m) return send(Protocol::error({}, -32700, "not valid JSON: " + why));
        if ((*m)["method"].str() == "notifications/cancelled") return cancel((*m)["params"]["requestId"]);
        if (!Protocol::isSlow(*m)) {
            if (auto a = protocol_.answer(*m, nullptr)) send(*a);
            return;
        }
        auto call = std::make_shared<Call>();
        const std::string key = (*m)["id"].dump();
        {
            std::lock_guard lock(mutex_);
            if (running_.size() < kMaxRunning && running_.emplace(key, call).second) {
                std::thread([this, call, key, m = std::move(*m)] { run(call, key, m); }).detach();
                return;
            }
        }
        send(Protocol::error((*m)["id"], -32600, "too many calls at once, or this id is still in use"));
    }

    void tooLong() { send(Protocol::error({}, -32600, "the message is too long")); }

    void finish()
    {
        for (DWORD waited = 0; waited < kFinishMs; waited += 10) {
            {
                std::lock_guard lock(mutex_);
                if (running_.empty()) return;
            }
            Sleep(10);
        }
    }

private:
    struct Call {
        HANDLE cancelled = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        ~Call() { if (cancelled) CloseHandle(cancelled); }
    };

    void run(const std::shared_ptr<Call>& call, const std::string& key, const Json& m)
    {
        auto a = protocol_.answer(m, call->cancelled);
        std::lock_guard lock(mutex_);
        if (a && WaitForSingleObject(call->cancelled, 0) != WAIT_OBJECT_0) send(*a);
        running_.erase(key);
    }

    void cancel(const Json& id)
    {
        std::lock_guard lock(mutex_);
        if (auto it = running_.find(id.dump()); it != running_.end()) SetEvent(it->second->cancelled);
    }

    void send(const Json& j)
    {
        std::string line = j.dump() + "\n";
        std::lock_guard lock(outMutex_);
        for (size_t at = 0; at < line.size();) {
            DWORD n = 0;
            if (!WriteFile(out_, line.data() + at, (DWORD)(line.size() - at), &n, nullptr)) return;
            at += n;
        }
    }

    HANDLE out_;
    Protocol protocol_;
    std::mutex mutex_;                                      // running_
    std::map<std::string, std::shared_ptr<Call>> running_;
    std::mutex outMutex_;
};

} // namespace

int run(HANDLE in, HANDLE out)
{
    static Session session(out);        // static: a call that outlives finish() still has it
    LineReader reader(kMaxMessage);
    std::string line;
    char buf[8192];
    DWORD n = 0;
    while (ReadFile(in, buf, sizeof buf, &n, nullptr) && n) {
        reader.feed({ buf, n });
        for (;;) {
            LineReader::Result r = reader.next(line);
            if (r == LineReader::Result::NeedMore) break;
            if (r == LineReader::Result::TooLong) session.tooLong();
            else if (!line.empty()) session.message(line);
        }
    }
    session.finish();
    return 0;
}

} // namespace cunductor::helper
