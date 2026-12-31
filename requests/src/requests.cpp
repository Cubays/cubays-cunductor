#include "cunductor/requests.h"

#include "cunductor/host.h"
#include "desk_live.h"
#include "list.h"

namespace cunductor::requests {
namespace {

struct Entry {
    const char* op;
    Work (*begin)(const Request&);
    enum class Needs { Nothing, Tracks } needs = Needs::Nothing;     // the tracks of the project: not while it is being opened
    bool reads = false;             // only, and of many tracks
};

constexpr Entry::Needs Tracks = Entry::Needs::Tracks;
const Entry kRequests[] = {
    { "hello", hello },
    { "context", context, Tracks, true },
    { "project", project, Tracks, true },
    { "plugin", plugin, Tracks, true },
    { "channel", channel, Tracks, true },
    { "notes", notes, Tracks, true },
    { "song", song, Tracks, true },
    { "audio", audio, Tracks, true },
    { "find", find },
    { "task", task, Tracks },
    { "task_status", taskStatus },
    { "task_stop", taskStop },
    { "done", done },
    { "history", history },
    { "put_back", putBack, Tracks },
    { "put_back_status", putBackStatus },
    { "edit_history", editHistory },
    { "changes", changes, Tracks },
    { "play", play, Tracks },
    { "show", show, Tracks },
    { "listen", listen, Tracks },
    { "hear", hear, Tracks },
    { "meters", meters, Tracks },
};

} // namespace

Work answer(const Request& r)
{
    const Entry* entry = nullptr;
    for (const Entry& e : kRequests)
        if (r.op == e.op) entry = &e;
    if (!entry) return inOneTurn(Reply::refused(code::unknownOp));
    // The switch counts in every turn: he may turn it off while a long request is on its way.
    return [r, entry, work = Work()]() mutable -> std::optional<Reply> {
        if (!host::sharing()) {
            host::log("a request was refused: sharing is off");
            return Reply::refused(code::sharingOff);
        }
        bool loads = false;
        if (!work && entry->needs == Tracks) host::readTogether([&] { loads = host::projectLoads(); });
        if (loads) {
            host::log(r.op + ": not while the project is being opened");
            return Reply::refused(code::loading);
        }
        std::optional<Reply> reply;
        const auto step = [&] {
            if (!work) work = entry->begin(r);
            reply = work();
        };
        if (entry->reads) host::readTogether(step);
        else step();
        // The client sees with every answer whether it may change something.
        if (reply && reply->ok && reply->result.isObject() && liveDesk()) {
            reply->result.set("mode", liveDesk()->heard(r.process));
            liveChanges()->heard(liveDesk()->rounds());
            // Instance discovery is not an AI operation.
            if (r.op != "hello" && liveDesk()->takeAudioCheck()) reply->result.set("_check_audio_paths", true);
        }
        return reply;
    };
}

} // namespace cunductor::requests
