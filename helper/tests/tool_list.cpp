// The list of tools is what a client reads before the first question: its size, the one line each kind of step has there, and how
// the rest is looked up.
#include <algorithm>
#include <cstdio>
#include <string>

#include "protocol.h"
#include "steps/list.h"
#include "tool.h"
#include "tools/step_kind.h"

using namespace cunductor;
using namespace cunductor::helper;

namespace {

int failures = 0;
#define CHECK(x) ((x) ? 0 : (++failures, printf("FAILED %s:%d  %s\n", __FILE__, __LINE__, #x)))

constexpr size_t kLongestLine = 220, kLongestText = 4096;       // some clients cut a tool's description there
constexpr size_t kLargestList = 60000;

Json ask(Protocol& p, const char* tool, Json arguments)
{
    const Json call = Json::object().set("jsonrpc", "2.0").set("id", 1).set("method", "tools/call").set("params", Json::object().set("name", tool).set("arguments", std::move(arguments)));
    return p.answer(call, nullptr).value_or(Json())["result"];
}
Json json(const char* text) { return Json::parse(text).value_or(Json()); }

void lines()
{
    const Json all = steps::stepSchema(), listed = steps::stepLines()["properties"]["kind"];
    const std::string text = listed["description"].str() + '\n';
    CHECK(listed["enum"].items().size() == all["anyOf"].items().size());
    for (const Json& step : all["anyOf"].items()) {
        const Json& kind = step["properties"]["kind"];
        const std::string name = kind["enum"].items()[0].str();
        const size_t at = text.find('\n' + name + '('), end = at == std::string::npos ? at : text.find('\n', at + 1);
        const std::string line = at == std::string::npos ? std::string() : text.substr(at + 1, end - at - 1);
        const size_t says = line.find("): ");
        const bool good = !line.empty() && line.size() <= kLongestLine && says != std::string::npos && line.size() > says + 10 && line.ends_with('.');
        if (!good) ++failures, printf("FAILED %s: its line is missing, empty, without a full stop or too long (%d, at most %d): %s\n", name.c_str(), (int)line.size(), (int)kLongestLine, line.c_str());
    }
}

void lookedUp()
{
    Protocol p(allTools());
    p.answer(json("{\"jsonrpc\":\"2.0\",\"id\":0,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2025-06-18\"}}"), nullptr);
    const Json two = ask(p, "cunductor_steps", json("{\"kinds\":[\"notes.write\",\"nope\",\"audio.copy\"]}"));
    CHECK(!two["isError"].boolOr(true) && two["structuredContent"]["kinds"].items().size() == 2 && two["structuredContent"]["kinds"].items()[1].dump() == steps::kindSchema("audio.copy").dump());
    CHECK(two["structuredContent"]["message"].str().starts_with("There is no such kind: \"nope\""));
    CHECK(ask(p, "cunductor_steps", json("{\"kinds\":[\"nope\"]}"))["isError"].boolOr(false) && ask(p, "cunductor_steps", json("{\"kinds\":[]}"))["isError"].boolOr(false));
    CHECK(!ask(p, "cunductor_steps", json("{\"kinds\":[\"notes.write\"],\"instance\":\"c1-00001\"}"))["isError"].boolOr(true));

    // The check knows all of it, and the refusal teaches the kind.
    const Json refused = ask(p, "cunductor_task", json("{\"key\":\"k\",\"title\":\"t\",\"steps\":[{\"kind\":\"part.delete\",\"part\":\"m-1\"},{\"kind\":\"part.create\",\"track\":\"t-1\",\"bar\":1,\"bars\":1,\"notes\":[]}]}"));
    CHECK(refused["isError"].boolOr(false) && refused["structuredContent"]["message"].str().starts_with("Number 2 in \"steps\" is wrong. There is no argument of that name."));
    CHECK(refused["structuredContent"]["step_kind"].dump() == steps::kindSchema("part.create").dump());
    CHECK(!ask(p, "cunductor_task", json("{\"key\":\"k\",\"title\":\"t\",\"steps\":[{\"kind\":\"volume\"}]}"))["structuredContent"].has("step_kind"));

    const Json sent = json("{\"steps\":[{\"kind\":\"audio.stretch\",\"event\":\"a-1\"}]}");
    const auto from = [&](const char* reason, int step) { return withItsKind({ Json::object(), true }, sent, Json::object().set("reason", reason).set("step", step)).data.has("step_kind"); };
    CHECK(from("bad_step", 1) && !from("bad_step", 2) && !from("gone", 1) && !withItsKind({ Json::object(), false }, sent, json("{\"reason\":\"bad_step\",\"step\":1}")).data.has("step_kind"));
}

void size()
{
    size_t whole = 0;
    for (const Tool& t : allTools()) {
        CHECK(t.inputSchema()["properties"].has("instance"));
        const size_t text = std::string(t.description).size(), one = text + t.inputSchema().dump().size();
        whole += one;
        if (text > kLongestText) ++failures, printf("FAILED %s: its description has %d characters, and a client reads %d of them\n", t.name, (int)text, (int)kLongestText);
        if (std::string(t.name) == "cunductor_task") printf("cunductor_task: %d bytes, with the texts of all kinds %d\n", (int)one, (int)(text + t.fullSchema().dump().size()));
    }
    printf("the list of tools: %d bytes\n", (int)whole);
    CHECK(whole < kLargestList);
}

} // namespace

int toolList()
{
    lines();
    lookedUp();
    size();
    return failures;
}
