// The pipe between cunductor-mcp.exe and the mod. One connection carries one request and one reply, each one line of JSON:
//   -> {"v":1,"op":"context","wait_ms":3000,"args":{}}
//   <- {"v":1,"ok":true,"result":{...}}      or      {"v":1,"ok":false,"code":"busy"}
// The mod sends codes; the sentence a client reads is written by the helper.
#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "cunductor/json.h"

namespace cunductor {

constexpr int kWireVersion = 1;                     // raise when an older side would misread a message
constexpr size_t kMaxRequestLine = 64 * 1024;
constexpr size_t kMaxReplyLine = 1024 * 1024;
constexpr int kMaxWaitMs = 10000;

namespace code {
inline constexpr char busy[] = "busy";                      // not finished within wait_ms, and nothing of it is running or will run
inline constexpr char started[] = "started";                // it ran into wait_ms while a turn of it was running: outcome not known
inline constexpr char stopping[] = "stopping";              // the mod is unloading, reloading or Cubase is closing
inline constexpr char sharingOff[] = "sharing_off";
inline constexpr char changing[] = "changing";              // the selection, the track list or the project is changing right now: ask again
inline constexpr char loading[] = "loading";                // the project is being opened: its tracks are not there yet
inline constexpr char oldId[] = "old_id";                   // a track or plug-in id from before a project switch or a reload
inline constexpr char unknownId[] = "unknown_id";
inline constexpr char gone[] = "gone";                      // the plug-in or parameter was removed or replaced
inline constexpr char noParameters[] = "no_parameters";
inline constexpr char badRequest[] = "bad_request";
inline constexpr char unknownOp[] = "unknown_op";
inline constexpr char otherVersion[] = "other_version";
inline constexpr char failed[] = "failed";
}

struct Request {
    std::string op;
    int waitMs = 3000;          // how long the mod may wait for Cubase's UI thread
    Json args = Json::object();
    uint32_t process = 0;       // in the mod: the cunductor-mcp.exe that asks. Not part of the line, the pipe knows it
};

struct Reply {
    bool ok = false;
    std::string code;           // set when !ok
    Json result;                // set when ok

    static Reply good(Json result) { return { true, {}, std::move(result) }; }
    static Reply refused(const char* code) { return { false, code, {} }; }
};

// The work of one request in the mod. Each call is one turn of Cubase's UI thread and has to be short; nothing = call me again
// in a later turn. It may be dropped between two turns and on any thread, so it keeps nothing of Cubase open in between.
using Work = std::function<std::optional<Reply>()>;
inline Work inOneTurn(Reply r) { return [r = std::move(r)]() -> std::optional<Reply> { return r; }; }

std::wstring pipeName(uint32_t processId);

std::string encode(const Request& r);               // with the line end
std::string encode(const Reply& r);
// "" when the line was read, else the code to refuse it with.
std::string decode(std::string_view line, Request& out);
std::string decode(std::string_view line, Reply& out);

} // namespace cunductor
