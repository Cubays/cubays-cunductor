#include "cunductor/messages.h"

#include <algorithm>

namespace cunductor {
namespace {

std::string open(std::string_view line, Json& out)
{
    auto v = Json::parse(line);
    if (!v || !v->isObject() || !(*v)["v"].isInt()) return code::badRequest;
    if ((*v)["v"].intOr(0) != kWireVersion) return code::otherVersion;
    out = std::move(*v);
    return {};
}

} // namespace

std::wstring pipeName(uint32_t processId)
{
    return L"\\\\.\\pipe\\cubays-cunductor-" + std::to_wstring(processId);
}

std::string encode(const Request& r)
{
    return Json::object().set("v", kWireVersion).set("op", r.op).set("wait_ms", r.waitMs).set("args", r.args).dump() + "\n";
}

std::string encode(const Reply& r)
{
    Json j = Json::object();
    j.set("v", kWireVersion).set("ok", r.ok);
    if (r.ok) j.set("result", r.result);
    else j.set("code", r.code);
    return j.dump() + "\n";
}

std::string decode(std::string_view line, Request& out)
{
    Json j;
    if (std::string why = open(line, j); !why.empty()) return why;
    if (!j["op"].isString() || (j.has("args") && !j["args"].isObject())) return code::badRequest;
    out.op = j["op"].str();
    out.waitMs = (int)std::clamp<int64_t>(j["wait_ms"].intOr(out.waitMs), 0, kMaxWaitMs);
    if (j.has("args")) out.args = j["args"];
    return {};
}

std::string decode(std::string_view line, Reply& out)
{
    Json j;
    if (std::string why = open(line, j); !why.empty()) return why;
    if (!j["ok"].isBool()) return code::badRequest;
    out.ok = j["ok"].boolOr(false);
    out.code = j["code"].str();
    out.result = j["result"];
    if (!out.ok && out.code.empty()) out.code = code::failed;
    return {};
}

} // namespace cunductor
