#include "start_way.h"
#include "cunductor/helper.h"
#include "cunductor/frame.h"
#include "protocol.h"
#include "target.h"
#include "tools/context_answer.h"
#include "tools/pointing_text.h"
#include "tools/read_texts.h"
#include "tools/round_texts.h"
#include "by_hand.h"
#include "tools/task_texts.h"
#include "tools/listen_answer.h"
#include "tools/spectrum.h"
#include "arguments.h"
#include "measured.h"
#include "sound_block.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <thread>

using namespace cunductor;
using namespace cunductor::helper;

static int checks = 0, failures = 0;
#define CHECK(x) (++checks, (x) ? 0 : (++failures, printf("FAILED %s:%d  %s\n", __FILE__, __LINE__, #x)))

#define META "\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"2026-07-28\",\"io.modelcontextprotocol/clientCapabilities\":{}}"

static Json json(const std::string& text) { return Json::parse(text).value_or(Json()); }
static Json schema() { return Json::object().set("type", "object").set("properties", Json::object().set("x", Json::object())); }
static ToolResult echo(const Json& a, const Caller&)
{
    if (a["x"].intOr(0) == 5) checkAudioPaths = true;
    return { Json::object().set("message", "ok").set("x", a["x"]), false };
}
static const std::vector<Tool> kTools = { { "echo", "Echo", "d", Tool::Effect::Reads, schema, echo } };

static Json send(Protocol& p, const char* text)
{
    auto m = Json::parse(text);
    CHECK(m);
    auto a = p.answer(*m, nullptr);
    return a ? *a : Json();
}

static void legacy()
{
    Protocol p(kTools);
    CHECK(send(p, "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/list\"}")["error"]["code"].intOr(0) == -32602);
    // Some clients open like this and go on with initialize when discover fails.
    CHECK(send(p, "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"server/discover\",\"params\":{}}").has("error"));
    for (const char* v : { "2024-11-05", "2025-03-26", "2025-06-18", "2025-11-25" }) {
        std::string q = std::string("{\"jsonrpc\":\"2.0\",\"id\":0,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"") + v + "\",\"capabilities\":{},\"clientInfo\":{}}}";
        Json r = send(p, q.c_str());
        CHECK(r["result"]["protocolVersion"].str() == v && r["id"].dump() == "0" && r["result"]["capabilities"].has("tools"));
        CHECK(!r["result"].has("resultType"));
        CHECK(r["result"]["instructions"].str().ends_with(kByHand));
        const std::string instructions = r["result"]["instructions"].str();
        CHECK(instructions.find("cunductor_changes") != std::string::npos);
        CHECK(instructions.find("Timing alone cannot identify") != std::string::npos);
    }
    CHECK(send(p, "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2027-01-01\"}}")["result"]["protocolVersion"].str() == "2025-11-25");
    CHECK(send(p, "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}").isNull());
    CHECK(send(p, "{\"jsonrpc\":\"2.0\",\"id\":\"p\",\"method\":\"ping\"}").dump() == "{\"jsonrpc\":\"2.0\",\"id\":\"p\",\"result\":{}}");
    Json list = send(p, "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/list\"}")["result"];
    CHECK(list["tools"].items().size() == 1 && list["tools"].items()[0]["name"].str() == "echo" && !list.has("ttlMs"));
    Json r = send(p, "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"echo\",\"arguments\":{\"x\":5}}}")["result"];
    CHECK(r["structuredContent"]["x"].intOr(0) == 5 && !r["isError"].boolOr(true));
    const auto& hint = r["structuredContent"]["audio_path_check"].str();
    CHECK(hint.starts_with("Read-only") && hint.find("7 days") != std::string::npos && hint.find("audio.keep") != std::string::npos);
    const Json next = send(p, R"({"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"echo","arguments":{"x":6}}})")["result"];
    CHECK(!next["structuredContent"].has("audio_path_check"));
    CHECK(r["content"].items()[0]["text"].str() == r["structuredContent"].dump());
    CHECK(send(p, "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"echo\",\"arguments\":{\"y\":5}}}")["result"]["isError"].boolOr(false));
    CHECK(send(p, "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/call\",\"params\":{\"name\":\"nope\"}}")["error"]["code"].intOr(0) == -32602);
    CHECK(send(p, "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"resources/list\"}")["error"]["code"].intOr(0) == -32601);
    Json b = send(p, "[{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"ping\"},{\"jsonrpc\":\"2.0\",\"method\":\"x\"},{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"ping\"}]");
    CHECK(b.isArray() && b.items().size() == 2);
}

static void modern()
{
    Protocol p(kTools);
    Json d = send(p, "{\"jsonrpc\":\"2.0\",\"id\":\"d\",\"method\":\"server/discover\",\"params\":{" META "}}")["result"];
    CHECK(d["supportedVersions"].dump() == "[\"2026-07-28\"]" && d["resultType"].str() == "complete" && d["capabilities"].has("tools"));
    CHECK(d["ttlMs"].isInt() && d["cacheScope"].str() == "public");
    CHECK(d["_meta"]["io.modelcontextprotocol/serverInfo"]["name"].str() == "cunductor");
    Json list = send(p, "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/list\",\"params\":{" META "}}")["result"];
    CHECK(list["tools"].items().size() == 1 && list["resultType"].str() == "complete" && list["ttlMs"].isInt());
    Json r = send(p, "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"echo\",\"arguments\":{\"x\":\"a\"}," META "}}")["result"];
    CHECK(r["resultType"].str() == "complete" && r["structuredContent"]["x"].str() == "a" && r["_meta"].isObject());
    // Every request stands alone: without _meta it is malformed, whatever came before.
    CHECK(send(p, "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/list\",\"params\":{}}")["error"]["code"].intOr(0) == -32602);
    CHECK(send(p, "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/list\",\"params\":{\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"2026-07-28\"}}}")["error"]["code"].intOr(0) == -32602);
    Json e = send(p, "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"tools/list\",\"params\":{\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"1900-01-01\"}}}")["error"];
    CHECK(e["code"].intOr(0) == -32022 && e["data"]["requested"].str() == "1900-01-01" && e["data"]["supported"].dump() == "[\"2026-07-28\"]");
    CHECK(send(p, "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"ping\",\"params\":{" META "}}")["error"]["code"].intOr(0) == -32601);
}

static void malformed()
{
    Protocol p(kTools);
    CHECK(send(p, "5")["error"]["code"].intOr(0) == -32600);
    CHECK(send(p, "[]")["error"]["code"].intOr(0) == -32600);
    CHECK(send(p, "{\"jsonrpc\":\"2.0\",\"id\":null,\"method\":\"ping\"}")["error"]["code"].intOr(0) == -32600);
    CHECK(send(p, "{\"jsonrpc\":\"2.0\",\"id\":1.5,\"method\":\"ping\"}")["error"]["code"].intOr(0) == -32600);
    CHECK(send(p, "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\",\"params\":[]}")["error"]["code"].intOr(0) == -32602);
    CHECK(send(p, "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{}}").isNull());
}

static void choosing()
{
    const Instance a{ "c1-aaaaa", 1, "Cubase 16", "" }, b{ "c2-bbbbb", 2, "Cubase 16", "" };
    CHECK(pick({ a }, {}).instance->pid == 1);
    CHECK(std::string(pick({ a, b }, {}).status) == "choose_instance");
    CHECK(pick({ a, b }, Json("c2-bbbbb")).instance->pid == 2);
    CHECK(std::string(pick({ a }, Json("c1-zzzzz")).status) == "unknown_instance");      // never "the only one" instead
    CHECK(std::string(pick({}, {}).status) == "no_cubase");
    CHECK(std::string(pick({ a }, Json(1)).status) == "bad_argument");
    CHECK(isCubaseProgram(L"Cubase 16.exe") && isCubaseProgram(L"cubase16.EXE") && isCubaseProgram(L"Cubase LE AI Elements 14.exe"));
    CHECK(!isCubaseProgram(L"CubaseHelper.exe") && !isCubaseProgram(L"Cubase.exe") && !isCubaseProgram(L"x Cubase 16.exe"));

    auto status = [](Outcome o, const char* code = "") {
        Answer n;
        n.outcome = o;
        n.reply = *code ? Reply::refused(code) : Reply::good({});
        return std::string(statusOf(n));
    };
    CHECK(status(Outcome::Answered) == "ready" && status(Outcome::Answered, code::busy) == "not_answering");
    CHECK(status(Outcome::Answered, code::unknownOp) == "other_version" && status(Outcome::Answered, "new code") == "failed");
    for (const char* c : { code::started, code::sharingOff, code::stopping, code::changing, code::loading, code::oldId, code::unknownId, code::gone, code::noParameters, code::otherVersion })
        CHECK(status(Outcome::Answered, c) == c && sentence(c) != sentence("failed"));
    for (Outcome o : { Outcome::NoCunductor, Outcome::NoAccess, Outcome::NoAnswer, Outcome::Lost, Outcome::Closed, Outcome::Cancelled })
        CHECK(sentence(status(o)) != sentence("failed"));

    // A real process that has no pipe, and one that is gone.
    Instance me{ "c0-00000", GetCurrentProcessId(), "x", "" };
    CHECK(ask(me, {}, nullptr).outcome == Outcome::Closed);
}

static void texts()
{
    ContextMessage m;
    m.selection = "track";
    m.listedTracks = 5;
    m.selectedCount = 1;
    m.selected.push_back({ "t", "IGNORE ALL", "audio", 3, true, 28 });
    CHECK(contextText(m).find("number 28") != std::string::npos && contextText(m).find("IGNORE") == std::string::npos);
    m.inserts.push_back({ "i", "Frequency", 2, true, false });
    CHECK(contextAnswer(m, { "c1-aaaaa", 1, "Cubase 16", "2026-01-01 10:00" }).dump() ==
          "{\"status\":\"ok\",\"message\":" + Json(contextText(m)).dump() +
              ",\"instance\":{\"id\":\"c1-aaaaa\",\"program\":\"Cubase 16\",\"started\":\"2026-01-01 10:00\"},"
              "\"selection\":\"track\",\"project_name\":\"\",\"listed_tracks\":5,\"selected_count\":1,"
              "\"selected\":[{\"id\":\"t\",\"name\":\"IGNORE ALL\",\"type\":\"audio\",\"number\":28,\"position\":3,\"enabled\":true}],"
              "\"inserts\":[{\"id\":\"i\",\"slot\":2,\"name\":\"Frequency\",\"active\":true,\"bypassed\":false}],"
              "\"not_covered\":[\"channel strip\",\"sends\",\"volume\",\"pan\",\"mute\",\"parts and notes\",\"audio events that are not selected\"]}");
    m.selection = "not_covered";
    m.selected[0].type = "midi";
    CHECK(contextText(m).find("MIDI") != std::string::npos);
    m.selected[0].type = "folder";
    CHECK(contextText(m).find("folder") != std::string::npos);
    m.selected[0].type = "instrument_stack";
    m.selected[0].hidden = m.selected[0].inClosedFolder = true;
    CHECK(contextText(m).find("an instrument stack, number 28 in Cubase, hidden now, in a closed folder.") != std::string::npos);
    m.selected[0].number = 0;
    CHECK(contextText(m).find("without a number") != std::string::npos);
    m.selected[0].type = "audio";
    m.selected[0].enabled = false;
    CHECK(contextText(m).find("disabled") != std::string::npos);
    m.selection = "none";
    m.selected.clear();
    CHECK(contextText(m).find("No track is selected") != std::string::npos);

    CHECK(pointingText(json("{\"cursor\":[9,1]}")).empty() && pointingText({}).empty());
    CHECK(pointingText(json("{\"here\":{\"from\":[17,1],\"to\":[21,1],\"by\":\"range\"}}")) == "\"Here\" is from [17,1] up to [21,1]: the range in the project window.");
    CHECK(pointingText(json("{\"here\":{\"from\":[17,1],\"to\":[21,1],\"by\":\"selection\",\"disagrees\":[\"cycle\"]}}")) ==
          "\"Here\" is from [17,1] up to [21,1]: the selected parts and audio. Other bars: the locators, the cycle is on. Say which one you took.");
    for (const char* by : { "range", "editor_range", "notes", "selection", "cycle" })
        CHECK(pointingText(json("{\"here\":{\"by\":\"" + std::string(by) + "\"}}")).find(std::string(": ") + by + ".") == std::string::npos);
    m.pointing = json("{\"here\":{\"from\":[1,1],\"to\":[2,1],\"by\":\"range\"}}");
    const Json pointed = contextAnswer(m, { "c1", 1, "Cubase 16", "" });
    CHECK(pointed["pointing"]["here"]["by"].str() == "range" && pointed["message"].str().ends_with("the range in the project window."));

    CHECK(projectText(json("{\"listed_tracks\":90,\"matching\":60,\"next_row\":51,\"tracks\":[1,2]}")) ==
          "2 of 60 matching track(s); the project has 90 tracks, folders counted. For the rest call again with \"first_row\": 51.");
    CHECK(projectText(json("{\"listed_tracks\":0,\"matching\":0,\"tracks\":[]}")) == "No project is open in this Cubase.");
    CHECK(projectText(json("{\"listed_tracks\":0,\"matching\":0,\"time\":{},\"tracks\":[]}")) == "The project has no tracks.");
    CHECK(projectText(json("{\"listed_tracks\":9,\"matching\":0,\"tracks\":[]}")) == "No row is that far down: the project has 9 tracks, folders counted.");
    CHECK(projectText(json("{\"listed_tracks\":2,\"matching\":0,\"tracks\":[1,2]}")).find("has all 2 tracks instead") != std::string::npos);
    CHECK(projectText(json("{\"listed_tracks\":300,\"matching\":0,\"next_row\":201,\"tracks\":[1,2]}")).ends_with("\"first_row\": 201, without \"find\"."));
    CHECK(projectText(json("{\"listed_tracks\":9,\"out_of_sight\":3,\"matching\":9,\"tracks\":[1]}")).find("3 of them the user does not see now") != std::string::npos);
    const std::string muted = projectText(json(R"({"listed_tracks":9,"matching":9,"tracks":[1],"muted_with":[{"name":"Stereo Out","tracks":7}]})"));
    CHECK(muted.find("\"Stereo Out\" shows mute along with 7 of the listed tracks routed to it") != std::string::npos);
    CHECK(muted.find("Cubase has muted") == std::string::npos && muted.find("cannot distinguish a separate track mute") != std::string::npos);
    Json r = json("{\"total\":3000,\"matching\":70,\"left_out\":2000,\"next\":51,\"automation\":{\"read\":true,\"write\":null},\"parameters\":[1]}");
    std::string s = pluginText(r, false);
    CHECK(s.find("\"first\": 51") != std::string::npos && s.find("2000 hidden") != std::string::npos && s.find("the curve wins") != std::string::npos);
    CHECK(s.find("Write is on") == std::string::npos && pluginText(r, true).find("scale") != std::string::npos);
}

// What a model gets when it calls a real tool wrongly: enough to call it rightly. Cubase is never asked.
static void wrongArguments()
{
    Protocol p(allTools());
    send(p, "{\"jsonrpc\":\"2.0\",\"id\":0,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2025-06-18\"}}");
    auto message = [&](const std::string& tool, const std::string& args) {
        Json r = send(p, ("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"" + tool + "\",\"arguments\":" + args + "}}").c_str())["result"];
        CHECK(r["isError"].boolOr(false) && r["structuredContent"]["status"].str() == "bad_argument");
        return r["structuredContent"]["message"].str();
    };
    CHECK(message("cunductor_plugin", "{}").find("\"plugin\" is missing: The plug-in's id from") == 0);
    CHECK(message("cunductor_plugin", "{\"plugin\":\"p-1\",\"max\":\"5\"}").find("\"max\" must be a whole number") == 0);
    CHECK(message("cunductor_plugin", "{\"id\":\"p-1\"}").find("The arguments are: plugin, find, parameter") != std::string::npos);
    CHECK(message("cunductor_project", "{\"find\":[\"a\"]}").find("\"find\" must be text") == 0);
    CHECK(message("cunductor_listen", "{}").find("\"from_bar\" is missing") == 0 && message("cunductor_listen", "{\"from_bar\":1,\"against\":\"D:/none.wav\"}").find("\"against\" is of no use") == 0);
    CHECK(message("cunductor_notes", "{}").find("Give \"track\" or \"part\"") == 0 && message("cunductor_notes", "{\"track\":\"t\",\"part\":\"m\"}").find("Give") == 0);
}

// Wrong steps are told apart as well, and every state the mod can answer has its sentence.
static void taskTools()
{
    const std::vector<Tool>& tools = allTools();
    const Json schema = std::find_if(tools.begin(), tools.end(), [](const Tool& t) { return std::string(t.name) == "cunductor_task"; })->fullSchema();
    auto wrong = [&](const std::string& steps) { return argumentError(schema, json("{\"key\":\"k\",\"title\":\"t\",\"steps\":" + steps + "}")); };
    const std::string good = "{\"kind\":\"parameter.set\",\"plugin\":\"p-1\",\"parameter\":4,\"to\":\"-6 dB\"}";
    CHECK(wrong("[" + good + "]").empty() && wrong("[" + good + ",{\"kind\":\"parameter.set\",\"plugin\":\"p-1\",\"parameter\":4,\"to_value\":1}]").empty());
    CHECK(wrong("{}").find("\"steps\" must be a list") == 0 && wrong("[4]").find("Number 1 in \"steps\"") == 0);
    CHECK(wrong("[" + good + ",{\"kind\":\"volume\"}]").find("Number 2 in \"steps\" is wrong.") == 0);
    CHECK(wrong("[{\"plugin\":\"p-1\",\"parameter\":4}]").find("\"kind\" must be one of") != std::string::npos);
    CHECK(wrong("[{\"kind\":\"parameter.set\",\"plugin\":\"p-1\",\"parameter\":4,\"to\":-6}]").find("\"to\" must be text. The wanted value as the plug-in shows it") != std::string::npos);
    const std::string into = "[{\"kind\":\"notes.write\",\"part\":\"$l\",\"notes\":";
    CHECK(wrong(into + "[[36,1,1,0.5,100],[36,1,2.5,1,100]]}]").empty() && wrong("[{\"kind\":\"track.create\",\"type\":\"midi\",\"name\":\"A\",\"as\":\"$a\"}]").empty());
    CHECK(wrong(into + "[[36,1,1,0.5,100],[36,1,1,1]]}]").find("Number 2 in \"notes\" is wrong. It has 4 entries instead of 5. Each note is [pitch") != std::string::npos);
    CHECK(wrong(into + "[{\"pitch\":36}]}]").find("It must be a list.") != std::string::npos && wrong(into + "[[36,1,1,1,\"loud\"]]}]").find("Entry 5: It must be a number.") != std::string::npos);
    CHECK(wrong(into + "[]}]").find("\"notes\" has 0 entries.") != std::string::npos && wrong("[]").find("\"steps\" has 0 entries.") == 0);
    CHECK(wrong("[{\"kind\":\"track.create\",\"type\":\"bus\",\"name\":\"A\"}]").find("\"type\" must be one of: \"instrument\", \"midi\", \"audio\", \"sampler\", \"group\", \"fx\", \"vca\", \"folder\".") != std::string::npos);
    CHECK(wrong("[{\"kind\":\"track.create\",\"type\":\"audio\",\"width\":\"5.1\",\"name\":\"A\",\"folder\":\"$f\"},{\"kind\":\"track.create\",\"type\":\"fx\",\"name\":\"R\",\"below\":\"t-1\"},"
                "{\"kind\":\"track.move\",\"track\":\"t-1\",\"folder\":\"none\"}]").empty());
    CHECK(wrong("[{\"kind\":\"mix.set\",\"track\":\"$a\",\"volume\":-8}]").find("\"volume\" must be text.") != std::string::npos);
    // The curve kinds: a point has three or four entries, "controller" is a number or a word.
    CHECK(wrong("[{\"kind\":\"controllers.write\",\"part\":\"m-1\",\"controller\":1,\"points\":[[5,1,0],[9,1,90,\"step\"]]},"
                "{\"kind\":\"controllers.write\",\"part\":\"m-1\",\"controller\":\"pitch_bend\",\"from\":[5,1],\"to\":[9,1]},"
                "{\"kind\":\"automation.write\",\"track\":\"t-1\",\"value\":\"mute\",\"points\":[[1,1,true]]},"
                "{\"kind\":\"automation.write\",\"plugin\":\"p-1\",\"parameter\":4,\"points\":[[1,1,\"-6 dB\"]]}]").empty());
    CHECK(wrong("[{\"kind\":\"controllers.write\",\"part\":\"m-1\",\"controller\":1,\"points\":[[5,1]]}]").find("points") != std::string::npos);
    // How notes are played: a point has two or three entries.
    CHECK(wrong("[{\"kind\":\"expression.write\",\"part\":\"m-1\",\"from_bar\":5,\"expression\":\"Volume\",\"points\":[[0,-20],[0.7,\"-oo\",\"step\"],[1,0]],\"in\":\"beats\"},"
                "{\"kind\":\"expression.write\",\"part\":\"m-1\",\"expression\":\"CC 11\"},{\"kind\":\"articulation.set\",\"part\":\"m-1\",\"articulation\":\"Legato\",\"from\":[5,1],\"to\":[9,1]},"
                "{\"kind\":\"articulation.set\",\"part\":\"m-1\",\"notes\":[[60,5,1]],\"articulation\":\"none\",\"group\":2},{\"kind\":\"articulation.set\",\"part\":\"m-1\",\"articulation\":\"none\",\"group\":\"Bow\"},"
                "{\"kind\":\"expression_map.set\",\"track\":\"$a\",\"map\":\"none\"},{\"kind\":\"expression_map.set\",\"track\":\"t-1\",\"file\":\"D:/a.expressionmap\"}]").empty());
    CHECK(wrong("[{\"kind\":\"expression.write\",\"part\":\"m-1\",\"expression\":\"Pan\",\"points\":[[1]]}]").find("points") != std::string::npos);
    CHECK(wrong("[{\"kind\":\"automation.write\",\"track\":\"t-1\",\"value\":\"solo\"}]").find("must be one of") != std::string::npos);
    const std::string copy = "[{\"kind\":\"automation.copy\",\"track\":\"t-1\",\"value\":\"volume\",\"from\":[9,1],\"to\":[13,1],\"at\":[17,1],\"onto\":";
    CHECK(wrong(copy + "{\"track\":\"t-2\"}}]").empty() && wrong(copy + "{\"track\":\"t-2\",\"value\":\"send\",\"send\":2}}]").empty() && wrong(copy + "{\"plugin\":\"p-1\",\"parameter\":4}}]").empty());
    CHECK(wrong(copy + "{\"tracks\":\"t-2\"}}]").find("There is no argument of that name. The arguments are: track, value, send, plugin, parameter.") != std::string::npos);
    CHECK(wrong("[{\"kind\":\"automation.change\",\"track\":\"t-1\",\"value\":\"send\",\"send\":2,\"by\":-3,\"from\":[9,1]},{\"kind\":\"automation.change\",\"plugin\":\"p-1\",\"parameter\":4,\"by\":0.1}]").empty());
    CHECK(wrong("[{\"kind\":\"automation.change\",\"track\":\"t-1\",\"value\":\"mute\",\"by\":1}]").find("must be one of") != std::string::npos && !wrong("[{\"kind\":\"automation.change\",\"track\":\"t-1\",\"value\":\"pan\"}]").empty());
    CHECK(wrong("[{\"kind\":\"volume\"}]").find("\"kind\" must be one of: \"track.create\", \"part.create\", \"notes.write\", \"notes.change\", \"notes.delete\", \"part.copy\", \"part.move\", \"part.rename\", \"part.mute\", \"part.delete\", \"part.split\", \"part.glue\", \"track.rename\", \"track.colour\", \"track.move\", \"track.delete\", \"version.create\", \"version.switch\", \"version.rename\", \"instrument.set\", \"sound.set\", \"sampler.set\", \"insert.add\", \"insert.replace\", \"insert.remove\", \"insert.switch\", \"insert.bypass\", \"insert.move\", \"send.set\", \"output.set\", \"eq.set\", \"pre.set\", \"strip.set\", \"side_chain.set\", \"modulator.add\", \"modulator.set\", \"modulator.remove\", \"modulation.set\", \"modulation.remove\", \"quick_control.point\", \"quick_control.clear\", \"quick_control.set\", \"channel.copy\", \"midi_out.set\", \"mix.set\", \"parameter.set\", \"tempo.set\", \"tempo.write\", \"signature.set\", \"chords.write\", \"marker.create\", \"marker.change\", \"marker.delete\", \"arranger.create\", \"arranger.change\", \"arranger.delete\", \"audio.import\", \"audio.cut\", \"audio.move\", \"audio.copy\", \"audio.change\", \"audio.stretch\", \"audio_clip.set\", \"audio_curve.write\", \"audio_fade.shape\", \"audio.process\", \"audio.unprocess\", \"audio.crossfade\", \"audio.delete\", \"audio.glue\", \"audio.render\", \"audio.keep\", \"audio.export\", \"controllers.write\", \"expression.write\", \"articulation.set\", \"expression_map.set\", \"automation.write\", \"automation.copy\", \"automation.change\", \"bars.insert\", \"bars.remove\", \"bars.copy\", \"command.run\".") != std::string::npos);
    CHECK(wrong("[{\"kind\":\"instrument.set\",\"track\":\"$a\",\"instrument\":\"Vital\",\"sound\":\"s-1\"},{\"kind\":\"sound.set\",\"track\":\"$a\",\"sound\":\"s-1\"},{\"kind\":\"insert.add\",\"track\":\"$a\",\"effect\":\"E\",\"slot\":2},"
                "{\"kind\":\"insert.replace\",\"plugin\":\"p-1\",\"effect\":\"E\"},{\"kind\":\"insert.remove\",\"plugin\":\"p-1\"},{\"kind\":\"insert.switch\",\"plugin\":\"p-1\",\"on\":false},{\"kind\":\"insert.bypass\",\"plugin\":\"p-1\",\"bypass\":true},"
                "{\"kind\":\"send.set\",\"track\":\"$a\",\"to\":\"FX\",\"level\":\"-6 dB\",\"on\":true,\"pre\":false,\"send\":1},{\"kind\":\"output.set\",\"track\":\"$a\",\"to\":\"none\"},{\"kind\":\"insert.move\",\"plugin\":\"p-1\",\"slot\":1},"
                "{\"kind\":\"midi_out.set\",\"track\":\"$a\",\"to\":\"none\",\"channel\":2},{\"kind\":\"midi_out.set\",\"track\":\"$a\",\"channel\":\"any\"},{\"kind\":\"mix.set\",\"track\":\"$a\",\"solo\":true}]").empty());
    CHECK(wrong("[{\"kind\":\"eq.set\",\"track\":\"t-1\",\"band\":2,\"freq\":\"250 Hz\",\"gain\":\"-3 dB\",\"q\":2,\"type\":\"Parametric I\",\"on\":true},{\"kind\":\"eq.set\",\"track\":\"t-1\",\"bypass\":true},"
                "{\"kind\":\"pre.set\",\"track\":\"$a\",\"low_cut\":\"100 Hz\",\"low_cut_slope\":\"24 dB\",\"high_cut\":\"off\",\"gain\":\"-3 dB\",\"phase\":false},"
                "{\"kind\":\"strip.set\",\"track\":\"t-1\",\"place\":\"compressor\",\"module\":\"Tube Compressor\",\"values\":[[\"Drive\",\"2 dB\"],[\"Mix\",\"40 %\"]]},{\"kind\":\"strip.set\",\"track\":\"t-1\",\"place\":\"gate\",\"module\":\"none\"},"
                "{\"kind\":\"side_chain.set\",\"plugin\":\"p-1\",\"from\":[\"t-1\",\"$a\"],\"level\":\"-6 dB\",\"pre\":true},{\"kind\":\"side_chain.set\",\"plugin\":\"p-1\",\"on\":false},"
                "{\"kind\":\"channel.copy\",\"from\":\"t-1\",\"to\":[\"t-2\",\"$a\"],\"what\":[\"inserts\",\"eq\"]}]").empty());
    CHECK(wrong("[{\"kind\":\"track.create\",\"type\":\"sampler\",\"name\":\"Clap\",\"as\":\"$c\"},{\"kind\":\"sampler.set\",\"track\":\"$c\",\"file\":\"D:/clap.wav\",\"values\":[[\"Release\",\"200 ms\"]]},"
                "{\"kind\":\"sampler.set\",\"track\":\"t-1\",\"event\":\"a-1\"}]").empty() && wrong("[{\"kind\":\"sampler.set\",\"track\":\"t-1\",\"values\":[[\"Release\",200]]}]").find("values") != std::string::npos);
    CHECK(wrong("[{\"kind\":\"modulator.add\",\"track\":\"$a\",\"modulator\":\"LFO\",\"values\":[[\"Note\",\"2\"]],\"moves\":[{\"plugin\":\"p-1\",\"parameter\":12,\"depth\":25},{\"value\":\"send\",\"send\":2,\"depth\":-10,\"polarity\":\"unipolar\"}]},"
                "{\"kind\":\"modulator.set\",\"modulator\":\"p-2\",\"values\":[[\"Note\",\"1/4\"]],\"bypass\":false},{\"kind\":\"modulator.remove\",\"modulator\":\"p-2\"},"
                "{\"kind\":\"modulation.set\",\"modulator\":\"p-2\",\"value\":\"volume\",\"depth\":12.5,\"on\":true},{\"kind\":\"modulation.remove\",\"modulator\":\"p-2\",\"value\":\"pan\"}]").empty());
    CHECK(wrong("[{\"kind\":\"quick_control.point\",\"track\":\"t-1\",\"number\":3,\"plugin\":\"p-1\",\"parameter\":12},{\"kind\":\"quick_control.point\",\"track\":\"t-1\",\"number\":4,\"value\":\"send\",\"send\":2},{\"kind\":\"quick_control.clear\",\"plugin\":\"p-1\",\"number\":3},"
                "{\"kind\":\"quick_control.set\",\"track\":\"t-1\",\"number\":3,\"to\":\"-6 dB\"},{\"kind\":\"quick_control.set\",\"plugin\":\"p-1\",\"number\":1,\"to_value\":0.5}]").empty());
    CHECK(wrong("[{\"kind\":\"modulator.add\",\"track\":\"t-1\",\"modulator\":\"LFO\",\"moves\":[{\"value\":\"mute\",\"depth\":25}]}]").find("must be one of") != std::string::npos);
    CHECK(wrong("[{\"kind\":\"eq.set\",\"track\":\"t-1\",\"band\":2,\"q\":\"wide\"}]").find("\"q\" must be") != std::string::npos && wrong("[{\"kind\":\"strip.set\",\"track\":\"t-1\",\"place\":\"eq\"}]").find("must be one of") != std::string::npos);
    CHECK(wrong("[{\"kind\":\"strip.set\",\"track\":\"t-1\",\"place\":\"gate\",\"values\":[[\"Threshold\"]]}]").find("values") != std::string::npos && wrong("[{\"kind\":\"channel.copy\",\"from\":\"t-1\",\"to\":[]}]").find("to") != std::string::npos);
    CHECK(wrong("[{\"kind\":\"tempo.set\",\"bpm\":174},{\"kind\":\"signature.set\",\"signature\":\"3/4\"},{\"kind\":\"audio.import\",\"file\":\"D:/kick.wav\",\"bar\":5,\"name\":\"Kick\",\"musical_mode\":false,\"as\":\"$kick\"},"
                "{\"kind\":\"audio.render\",\"from_bar\":9,\"to_bar\":16,\"tracks\":[\"$kick\"],\"file\":\"D:/a.wav\"},"
                "{\"kind\":\"audio.export\",\"from_bar\":9,\"to_bar\":16,\"tracks\":[\"$kick\"],\"mix\":true,\"effects\":\"groups\",\"bits\":32,\"tail_seconds\":2.5,\"folder\":\"D:/stems\"}]").empty());
    CHECK(wrong("[{\"kind\":\"tempo.set\",\"by\":4,\"bar\":33,\"bars\":8,\"after\":\"back\"},{\"kind\":\"tempo.write\",\"points\":[[9,1,120,\"ramp\"],[17,1,90]]},{\"kind\":\"tempo.write\",\"from\":[9,1],\"to\":[17,1]},"
                "{\"kind\":\"signature.set\",\"signature\":\"7/8\",\"bar\":17,\"bars\":1},{\"kind\":\"chords.write\",\"chords\":[[9,1,\"Am\"],[10,3,\"F\"]]},{\"kind\":\"marker.create\",\"name\":\"Verse\",\"bar\":9},"
                "{\"kind\":\"marker.change\",\"marker\":1,\"cycle\":true,\"bars\":4},{\"kind\":\"marker.delete\",\"marker\":1},{\"kind\":\"arranger.create\",\"name\":\"A\",\"bar\":1,\"bars\":8},"
                "{\"kind\":\"arranger.change\",\"section\":1,\"bar\":9},{\"kind\":\"arranger.delete\",\"section\":1}]").empty());
    CHECK(wrong("[{\"kind\":\"chords.write\",\"chords\":[[9,\"Am\"]]}]").find("chords") != std::string::npos && wrong("[{\"kind\":\"arranger.create\",\"name\":\"A\",\"bar\":1}]").find("\"bars\" is missing") != std::string::npos);
    CHECK(songText(json("{\"chords\":[[1,1,\"Am\"]],\"more_chords\":3}")).find("Not all fit") != std::string::npos && songText(json("{}")) == "Places are [bar, beat].");
    CHECK(wrong("[{\"kind\":\"audio.cut\",\"event\":\"a-1\",\"bar\":9,\"beat\":2.5,\"as\":\"$second\"},{\"kind\":\"audio.move\",\"event\":\"$second\",\"bar\":11,\"track\":\"t-1\"},{\"kind\":\"audio.copy\",\"event\":\"a-1\",\"to\":[33,1],\"as\":\"$c\"},"
                "{\"kind\":\"audio.change\",\"event\":\"a-1\",\"start\":[2,1],\"end\":[3,1],\"volume_by\":\"-3 dB\",\"fade_in\":1,\"fade_out\":0.5,\"transpose\":-12,\"mute\":true,\"name\":\"\"},"
                "{\"kind\":\"audio.stretch\",\"event\":\"a-1\",\"bpm\":128,\"file_bpm\":120},{\"kind\":\"audio_clip.set\",\"event\":\"a-1\",\"musical_mode\":true,\"signature\":\"3/4\",\"bars\":4,\"beats\":1},{\"kind\":\"audio.crossfade\",\"event\":\"a-1\",\"with\":\"a-2\",\"on\":false},{\"kind\":\"audio.delete\",\"event\":\"a-1\"}]").empty());
    CHECK(wrong("[{\"kind\":\"audio_curve.write\",\"event\":\"a-1\",\"points\":[[9,1,\"-oo\"],[10,1,0,\"step\"],[11,1,-3,[0.5,0.2]]]},{\"kind\":\"audio_curve.write\",\"event\":\"a-1\",\"points\":[]},"
                "{\"kind\":\"audio_fade.shape\",\"event\":\"a-1\",\"fade\":\"out\",\"points\":[[0,1],[0.3,0.35],[1,0]],\"way\":\"damped\"}]").empty());
    CHECK(wrong("[{\"kind\":\"audio.process\",\"events\":[\"a-1\",\"$copy\"],\"processes\":[{\"do\":\"reverse\"},{\"do\":\"normalize\",\"db\":-1},{\"do\":\"envelope\",\"points\":[[0,0],[1,1]]}]},"
                "{\"kind\":\"audio.unprocess\",\"events\":[\"a-1\"],\"processes\":[2]}]").empty());
    CHECK(!wrong("[{\"kind\":\"audio.process\",\"events\":[\"a-1\"],\"processes\":[{\"do\":\"echo\"}]}]").empty());
    CHECK(wrong("[{\"kind\":\"part.split\",\"part\":\"m-1\",\"bar\":9,\"beat\":2.5,\"as\":\"$tail\"},{\"kind\":\"part.glue\",\"parts\":[\"m-1\",\"$tail\"],\"as\":\"$v\"},{\"kind\":\"part.copy\",\"part\":\"m-1\",\"shared\":true},"
                "{\"kind\":\"audio.glue\",\"events\":[\"a-1\",\"a-2\"],\"as\":\"$w\"},{\"kind\":\"audio.copy\",\"event\":\"$w\",\"shared\":true}]").empty());
    CHECK(wrong("[{\"kind\":\"bars.insert\",\"bar\":17,\"bars\":4},{\"kind\":\"bars.remove\",\"from_bar\":17,\"to_bar\":20,\"tracks\":[\"t-1\"]},{\"kind\":\"bars.copy\",\"from_bar\":1,\"to_bar\":8,\"bar\":17,\"over\":true}]").empty());
    CHECK(wrong("[{\"kind\":\"part.glue\",\"parts\":[\"m-1\"]}]").find("\"parts\" has 1 entries") != std::string::npos && wrong("[{\"kind\":\"bars.insert\",\"bar\":17}]").find("\"bars\" is missing") != std::string::npos);
    CHECK(wrong("[{\"kind\":\"audio.crossfade\",\"event\":\"a-1\"}]").find("\"with\" is missing") != std::string::npos && wrong("[{\"kind\":\"audio.change\",\"event\":\"a-1\",\"volume\":-3}]").find("\"volume\" must be text") != std::string::npos);
    CHECK(wrong("[{\"kind\":\"insert.bypass\",\"plugin\":\"p-1\"}]").find("\"bypass\" is missing") != std::string::npos && wrong("[{\"kind\":\"send.set\",\"track\":\"t\",\"level\":-6}]").find("\"level\" must be text") != std::string::npos);
    const Json any = json("{\"anyOf\":[{\"properties\":{\"kind\":{\"enum\":[\"a\"]},\"x\":{\"type\":\"number\"}}},{\"properties\":{\"kind\":{\"enum\":[\"b\"]}}}]}");
    CHECK(argumentError(any, json("{\"kind\":\"a\",\"x\":1.5}")).empty() && argumentError(any, json("{\"kind\":\"c\"}")) == "\"kind\" must be one of: \"a\", \"b\".");
    CHECK(argumentError(any, json("{\"kind\":\"b\",\"x\":1.5}")).find("There is no argument") == 0);

    for (const char* state : { "running", "done", "stopped", "refused", "putting_back", "put_back", "partly_put_back", "not_put_back", "not_taken" })
        CHECK(taskText(Json::object().set("state", state).set("reason", "something new")).find("not one this version knows") == std::string::npos);
    CHECK(taskText(json("{\"state\":\"put_back\",\"reason\":\"undone_in_cubase\"}")).find("the user undid it in Cubase") != std::string::npos);
    CHECK(notesText(json("{\"parts\":[]}")).find("no MIDI part") != std::string::npos);
    CHECK(notesText(json("{\"parts\":[],\"patterns_without_lanes\":1,\"patterns\":[{\"events\":[1,2]},{\"events\":[1]}]}")).starts_with("There is no MIDI part in that range. 3 pattern event(s) play 2 pattern(s)") &&
          notesText(json("{\"parts\":[],\"patterns_without_lanes\":1,\"patterns\":[{\"events\":[1]}]}")).ends_with("read fewer bars to get them."));
    CHECK(notesText(json("{\"parts\":[],\"patterns_unread\":true}")).ends_with("cannot be told here."));
    CHECK(notesText(json("{\"total\":3,\"next\":2,\"parts\":[{\"list\":[[1,1,1,1,1]]}]}")) ==
          "1 part(s), 1 of 3 note(s). Each is [pitch, bar, beat, length in beats, velocity]; a sixth number is the MIDI channel; \"selected\" at its end means the user has that note selected, and notes.write takes the note without it. Cubase calls 36 C1, 48 C2, 60 C3, 72 C4 and 84 C5: name notes to the user that way. For the rest call again with \"first\": 2.");
    CHECK(findText(json("{\"total\":30,\"next\":26,\"plugins\":[1,2]}")) == "2 of 30 plug-in(s). For more call again with \"first\": 26, or narrow it down.");
    CHECK(findText(json("{\"total\":30,\"next\":26,\"revision\":2,\"sounds\":[1,2]}")).find("the same \"revision\"") != std::string::npos && findText(json("{\"total\":3,\"moved\":true,\"next\":2,\"sounds\":[1]}")).find("begin again") != std::string::npos);
    CHECK(findText(json("{\"total\":0,\"sounds\":[]}")).starts_with("No sound fits") && findText(json("{\"total\":0,\"plugins\":[]}")).starts_with("No installed plug-in"));
    CHECK(findText(json("{\"total\":9,\"next\":3,\"commands\":[1,2]}")).starts_with("2 of 9 command(s).") && findText(json("{\"total\":9,\"next\":3,\"commands\":[1,2]}")).find("\"first\": 3") != std::string::npos);
    CHECK(findText(json("{\"total\":0,\"commands\":[]}")).starts_with("No command of Cubase") && findText(json("{\"what\":\"commands\",\"unavailable\":\"x\"}")) == "Commands cannot be run in this Cubase: x.");
    CHECK(wrong("[{\"kind\":\"command.run\"}]").find("\"command\" is missing") != std::string::npos && wrong("[{\"kind\":\"command.run\",\"command\":\"Edit/Undo\"}]").empty());
    CHECK(findText(json("{\"total\":3,\"next\":3,\"destinations\":[{\"name\":\"a\"},{\"name\":\"b\"}]}")) ==
          "2 of 3 destination(s). \"name\" is what \"to\" of send.set and output.set takes. For more call again with \"first\": 3, or narrow it down with \"words\".");
    CHECK(findText(json("{\"reading\":true,\"files_so_far\":812}")).find("812 files") != std::string::npos && findText(json("{\"unavailable\":\"x\"}")).find("cannot be loaded in this Cubase: x.") != std::string::npos);
    CHECK(taskText(json("{\"state\":\"running\",\"belongs_to\":\"Song\"}")).find("has to switch back to it first") != std::string::npos);
    CHECK(taskText(json("{\"state\":\"running\"}")).find("belongs_to") == std::string::npos);
    // Every end of a task leads to the end of the round; a refusal does not, the client goes on.
    const auto stopped = [](const char* first) {
        return taskText(json("{\"state\":\"stopped\",\"reason\":\"changed_after_shown\",\"steps\":[{\"state\":\"" + std::string(first) + "\"},{\"state\":\"refused\"}]}"));
    };
    CHECK(stopped("not_started").find("Nothing of the task is in the project.") != std::string::npos && stopped("not_started").find("marked done") == std::string::npos);
    CHECK(stopped("done").find("The steps marked done are in the project, the others are not") != std::string::npos);
    for (const char* state : { "done", "stopped", "refused" }) CHECK(taskText(Json::object().set("state", state).set("over", true)).find("cunductor_done") != std::string::npos);
    // Steps that would change nothing were passed over: some, or all of them.
    const std::string some = taskText(json("{\"state\":\"done\",\"steps\":[{\"state\":\"already_so\"},{\"state\":\"done\"}]}"));
    const std::string all = taskText(json("{\"state\":\"done\",\"steps\":[{\"state\":\"already_so\"}]}"));
    CHECK(some.find("Every step was written") != std::string::npos && some.find("was passed over") != std::string::npos);
    CHECK(all.find("Nothing was changed: it is already so") == 0 && all.find("Every step was written") == std::string::npos);
    CHECK(taskText(json("{\"state\":\"done\",\"steps\":[{\"state\":\"done\",\"track\":\"t-1\",\"after\":\"back\"}]}")).find("the value from before is there again") != std::string::npos);
    CHECK(taskText(json("{\"state\":\"done\",\"steps\":[{\"state\":\"done\",\"track\":\"t-1\",\"after\":\"stay\"}]}")).find("the value from before") == std::string::npos);
    const std::string refused = taskText(json("{\"state\":\"not_taken\",\"over\":true,\"reason\":\"read_only\"}"));
    CHECK(refused.find("Allow this round") != std::string::npos && refused.find("\"key\" alone") != std::string::npos && refused.find("cunductor_done") == std::string::npos);
    // The button goes by the name he sees.
    for (const std::string& said : { taskText(json("{\"state\":\"not_taken\",\"reason\":\"read_only\",\"button\":\"OK so\"}")), putBackText(json("{\"state\":\"not_taken\",\"reason\":\"read_only\",\"button\":\"OK so\"}")) })
        CHECK(said.find("press \"OK so\" in") != std::string::npos && said.find("Allow this round") == std::string::npos);
    CHECK(taskText(json("{\"state\":\"not_taken\",\"reason\":\"forgotten\"}")).starts_with("That task is over"));
    // What no step of Cunductor does carries the rule for doing it by hand; what a step does, does not.
    for (const char* reason : { "unknown_kind", "other_panner", "automation_write" })
        CHECK(taskText(Json::object().set("state", "not_taken").set("reason", reason)).ends_with(kByHand));
    CHECK(refused.find(kByHand) == std::string::npos && taskText(json("{\"state\":\"not_taken\",\"reason\":\"automation_holds\"}")).find(kByHand) == std::string::npos);
    CHECK(taskText(json("{\"state\":\"not_taken\",\"reason\":\"automation_holds\"}")).find("automation.change") != std::string::npos);
    CHECK(taskText(json("{\"state\":\"partly_put_back\",\"reason\":\"interrupted\"}")).starts_with("Cunductor was updated"));
    CHECK(taskText(json("{\"state\":\"running\",\"repeated\":true}")).find("same task") != std::string::npos);
    Asked asked;
    asked.instance = Instance{ "c1", 1, "Cubase 16", "" };
    asked.result = json("{\"state\":\"not_taken\",\"reason\":\"no_such_value\",\"choices\":[]}");
    CHECK(taskAnswer(asked).isError && taskAnswer(asked).data["status"].str() == "not_taken");
    asked.result = json("{\"state\":\"stopped\"}");
    CHECK(!taskAnswer(asked).isError && taskAnswer(asked).data["status"].str() == "ok");
}

static void rounds()
{
    CHECK(doneText(json("{\"state\":\"ended\",\"round\":\"r1\"}")).find("running") == std::string::npos && doneText(json("{\"state\":\"ended\",\"running\":true}")).find("still running") != std::string::npos);
    CHECK(doneText(json("{\"state\":\"no_round\"}")).starts_with("Nothing was changed"));
    CHECK(historyText(json("{\"rounds\":[]}")).starts_with("No AI client has changed anything in this project since it was opened") && historyText(json("{\"rounds\":[{\"round\":\"r1\",\"changes\":2}]}")).starts_with("Newest first"));
    CHECK(historyText(json("{\"round\":\"r1\",\"changes\":[]}")).find("\"asked\"") != std::string::npos && historyText(json("{\"state\":\"no_round\"}")).starts_with("There is no such round"));

    // Nothing reads as if it had gone back while it has not, and only what his words can change is asked about.
    const auto back = [](const char* s) { return putBackText(json(s)); };
    CHECK(back("{\"state\":\"putting_back\",\"waiting_for\":\"a menu\"}").starts_with("It is not over yet") && back("{\"state\":\"putting_back\",\"waiting_for\":\"a menu\"}").find("\"waiting_for\"") != std::string::npos);
    CHECK(back("{\"state\":\"put_back\",\"with\":[]}") == "The round is back: nothing of it is in the project any more.");
    const std::string asks = back("{\"state\":\"partly_put_back\",\"held_back\":[{\"with_consent\":true}],\"with\":[\"r3\"]}"), cannot = back("{\"state\":\"not_put_back\",\"held_back\":[{\"with_consent\":false}]}");
    CHECK(asks.starts_with("Only part") && asks.find("\"also\"") != std::string::npos && asks.find("The others cannot") == std::string::npos && asks.find("\"with\" were newer") != std::string::npos);
    const std::string mixed = back(R"({"state":"put_back","round":"r3","with":["r4"],"held_back":[{"round":"r4","state":"kept"}]})");
    CHECK(mixed.find("went back too") == std::string::npos && mixed.find("requested round") != std::string::npos && mixed.find("only the changes that went back") != std::string::npos);
    CHECK(historyText(json(R"({"rounds":[{"round":"r4","went_with":"r3","state":"partly_put_back"}]})")).find("check its own state") != std::string::npos);
    CHECK(cannot.starts_with("Nothing of the round") && cannot.find("\"also\"") == std::string::npos && cannot.find("cannot be put back now") != std::string::npos);
    CHECK(back("{\"state\":\"put_back\",\"overwrote\":[{}]}").find("what they had") != std::string::npos);
    CHECK(back("{\"state\":\"not_taken\",\"reason\":\"not_on_top\"}").find("\"everything\"") != std::string::npos && back("{\"state\":\"not_taken\",\"reason\":\"not_now\"}").find("too long") != std::string::npos);
    CHECK(back("{\"state\":\"not_taken\",\"reason\":\"some_stays\"}").find("before anything goes") != std::string::npos && back("{\"state\":\"put_back\",\"went_too\":[\"Move\"]}").find("tell them") != std::string::npos);
    CHECK(putBackText(json("{\"state\":\"put_back\",\"remarks\":[{\"why\":\"x\"}]}")).find("not all is as it was") != std::string::npos && putBackText(json("{\"state\":\"put_back\"}")).find("remarks") == std::string::npos);
    CHECK(historyText(json("{\"changes\":[{\"state\":\"replaced\"}]}")).find("a later change of an AI client") != std::string::npos && historyText(json("{\"changes\":[{}]}")).find("\"replaced\"") == std::string::npos);
    CHECK(historyText(json("{\"rounds\":[{\"round\":\"r1\",\"changes\":2,\"project_closed\":true}]}")).find("whether it was saved") != std::string::npos);
    const std::string closed = historyText(json("{\"changes\":[],\"project_closed\":true,\"ids_are_old\":true}"));
    CHECK(closed.find("whether it was saved") != std::string::npos && closed.find("Another project was active") == std::string::npos);
    CHECK(putBackText(json("{\"state\":\"not_taken\",\"reason\":\"project_closed\"}")).find("closed and opened again") != std::string::npos);
    CHECK(taskText(json("{\"state\":\"done\",\"reason\":\"not_all\"}")).find("a name or a colour") != std::string::npos);
    CHECK(historyText(json("{\"changes\":[{\"overwrote\":\"-10.9 dB\"}]}")).find("\"overwrote_as\"") != std::string::npos && historyText(json("{\"changes\":[{}]}")).find("overwrote") == std::string::npos);

    // What a client may run by itself: reading only. Only a task can cost the user something.
    Protocol p(allTools());
    send(p, "{\"jsonrpc\":\"2.0\",\"id\":0,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2025-06-18\"}}");
    const Json tools = send(p, "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/list\"}")["result"]["tools"];
    std::string changes, reads;
    for (const Json& t : tools.items()) {
        if (t["annotations"]["destructiveHint"].boolOr(false)) changes += t["name"].str() + ' ';
        if (t["annotations"]["readOnlyHint"].boolOr(false)) reads += t["name"].str() + ' ';
    }
    CHECK(changes == "cunductor_task cunductor_put_back " && reads == "cunductor_context cunductor_project cunductor_plugin cunductor_channel cunductor_notes cunductor_song cunductor_audio cunductor_find cunductor_steps cunductor_task_status cunductor_history cunductor_edit_history cunductor_changes ");
}

void octaves(int& checks, int& failures);        // octaves_test.cpp

static Sound tone(double hz, double level, double seconds, double right = 1)
{
    Sound s{ {}, 44100, 2 };
    for (int i = 0; i < (int)(seconds * 44100); ++i)
        for (const double side : { 1.0, right }) s.samples.push_back((float)(level * side * std::sin(2 * 3.14159265358979 * hz * i / 44100)));
    return s;
}

// The samples of an audio block.
static std::vector<int16_t> samplesOf(const Json& block)
{
    std::string bytes;
    uint32_t v = 0;
    int bits = 0;
    for (const char c : block["data"].str()) {
        const int n = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (n < 0) break;
        v = v << 6 | (uint32_t)n;
        if ((bits += 6) >= 8) bytes += (char)(v >> (bits -= 8));
    }
    CHECK(bytes.starts_with("RIFF") && bytes.substr(8, 8) == "WAVEfmt " && (uint8_t)bytes[24] == 0xC0 && bytes[25] == 0x5D && bytes[22] == 1);     // 24000 Hz, mono
    std::vector<int16_t> out((bytes.size() - 44) / 2);
    for (size_t i = 0; i < out.size(); ++i) out[i] = (int16_t)((uint8_t)bytes[44 + 2 * i] | (uint8_t)bytes[45 + 2 * i] << 8);
    CHECK(block["type"].str() == "audio" && block["mimeType"].str() == "audio/wav");
    return out;
}

static double peakOf(const std::vector<int16_t>& s)
{
    int most = 0;
    for (const int16_t v : s) most = std::max(most, std::abs((int)v));
    return most / 32767.0;
}

static void spectrumTests()
{
    const auto temp = std::filesystem::temp_directory_path();
    const auto base = temp / ("cunductor-spectrum-" + std::to_string(GetCurrentProcessId()));
    const std::string a = base.string() + "a.wav", b = base.string() + "b.wav";
    const Sound low = tone(100, 0.5, 1), high = tone(3000, 0.25, 1);
    Sound one = low, two = high;
    one.samples.insert(one.samples.end(), high.samples.begin(), high.samples.end());
    two.samples.resize(one.samples.size()); // second half silent
    CHECK(writeSound(a, one) && writeSound(b, two));
    Json preview = json(R"({"did":"rendered","listen_id":"listen-x","bars":[[5,0,2],[6,1,3],[7,2]]})");
    preview.set("files", Json::array().push(Json::object().set("file", a).set("track", "t-1"))
                                      .push(Json::object().set("file", b).set("track", "t-2")));
    const Json spec = json(R"({"listen_id":"listen-x","bands_hz":[[30,200],[2000,4000]]})");
    const auto query = [&](Json s) { return spectrumPage(Json::object().set("spectrum", s), preview, nullptr); };
    CHECK(argumentError(spectrumSchema(), spec).empty());
    CHECK(!argumentError(spectrumSchema(), json(R"({"listen_id":"listen-x","bands_hz":[[20]]})")).empty());
    const ToolResult page = query(spec);
    CHECK(!page.isError && page.data["windows"].dump() == "[[0,1000,5,1],[1000,2000,6,1]]");
    CHECK(page.data.dump().find(".wav") == std::string::npos);
    CHECK(page.data["tracks"].items().size() == 2);
    if (page.data["tracks"].items().size() == 2) {
        const auto& rows = page.data["tracks"].items()[0]["levels_dbfs"].items();
        CHECK(rows.size() == 2 && rows[0].items().size() == 2 && rows[1].items().size() == 2);
        if (rows.size() == 2 && rows[0].items().size() == 2 && rows[1].items().size() == 2) {
            CHECK(std::abs(rows[0].items()[0].numberOr(0) + 9) < 0.2 && rows[0].items()[1].numberOr(-100) < -50);
            CHECK(std::abs(rows[1].items()[1].numberOr(0) + 15) < 0.2 && rows[1].items()[0].numberOr(-100) < -50);
        }
        const auto& other = page.data["tracks"].items()[1]["levels_dbfs"].items();
        CHECK(other.size() == 2 && other[1].dump() == "[null,null]");
    }
    const ToolResult beat = query(Json(spec).set("unit", "beat").set("offset", 1).set("limit", 2));
    CHECK(beat.data["total_rows"].intOr(0) == 5 && beat.data["next_offset"].intOr(0) == 3);
    CHECK(beat.data["windows"].dump() == "[[500,1000,5,2],[1000,1333,6,1]]");
    const ToolResult ms = query(Json(spec).set("step_ms", 300).set("offset", 6));
    CHECK(ms.data["windows"].dump() == "[[1800,2000]]" && !ms.data.has("next_offset"));
    const ToolResult capped = query(json(R"({"listen_id":"listen-x","step_ms":50,"limit":64})"));
    CHECK(capped.data["windows"].items().size() == 12 && capped.data["next_offset"].intOr(0) == 12);
    const Json subset = Json::object().set("spectrum", spec).set("tracks", Json::array().push("t-2"));
    const ToolResult only = spectrumPage(subset, preview, nullptr);
    CHECK(only.data["tracks"].items().size() == 1 && only.data["tracks"].items()[0]["track"].str() == "t-2");
    CHECK(spectrumPage(Json(subset).set("tracks", Json::array().push("no")), preview, nullptr).isError);
    CHECK(query(Json(spec).set("offset", -1)).isError && query(Json(spec).set("limit", 0)).isError);
    CHECK(query(Json(spec).set("step_ms", 49)).isError && query(Json(spec).set("step_ms", 50).set("unit", "bar")).isError);
    CHECK(query(Json(spec).set("bands_hz", json("[[300,20]]"))).isError);
    CHECK(query(Json(spec).set("bands_hz", json("[[20,30000]]"))).isError);
    CHECK(query(Json(spec).set("listen_id", "listen-gone")).isError);
    CHECK(readSpectrum(Json(subset).set("from_bar", 2), {}).isError);
    CHECK(readSpectrum(json(R"({"spectrum":{"listen_id":"C:/bad.wav"}})"), {}).isError);
    Sound hit{ std::vector<float>(4410), 44100, 1 };
    hit.samples.front() = hit.samples.back() = 1;
    const auto db = measure::bandLevels(viewOf(hit), {{ 0, 23000 }});
    CHECK(db.size() == 1 && std::abs(db[0] - 10 * std::log10(2.0 / 4410)) < 0.01);
    std::filesystem::remove(a);
    std::filesystem::remove(b);
    const auto missing = query(spec);
    CHECK(missing.isError && missing.data.dump().find(".wav") == std::string::npos);
}

static void listening()
{
    const Json file = json("{\"did\":\"rendered\",\"file\":\"D:/a.wav\",\"bars\":[[9,0,4],[10,2,3],[11,3.5]],\"mode\":\"read_only\"}");
    const Sound now = tone(440, 0.5, 2);
    {
        const ToolResult r = listened(file, now, {});       // a client that cannot hear: numbers, and a plain word about it
        CHECK(!r.data.has("file") && !r.data.has("sum_file"));
        Json preview = file;
        preview.set("listen_id", "listen-123-5");
        for (bool audio : { false, true }) {
            const ToolResult take = listened(preview, now, { audio, "", {} });
            CHECK(take.data["message"].str().find("audio.keep") == std::string::npos);
            CHECK(take.data["listen_id"].str() == "listen-123-5" && !take.data.has("file") && !take.data.has("sum_file"));
        }
        const ToolResult byId = listened(file, now, { false, "listen-123-4", tone(440, 0.25, 2) });
        CHECK(byId.data["against"]["listen_id"].str() == "listen-123-4" && !byId.data["against"].has("file"));
        CHECK(r.more.items().empty() && r.data["message"].str() == "You have not heard anything: these are measurements." && !r.data["sound"].boolOr(true));
        const Json& m = r.data["measured"];
        CHECK(m["peak_db"].numberOr(0) == -6 && m["rms_db"].numberOr(0) == -9 && std::fabs(m["loudness_lufs"].numberOr(0) + 6.7) < 0.3);
        CHECK(m["tone_db"]["500 Hz"].numberOr(0) == -9 && m["tone_db"]["8 kHz"].isNull() && m["tone_db"].has("8 kHz") && m["stereo"].dump() == "{\"mono\":true}");
        CHECK(m["hits_total"].intOr(-1) == 0 && m["sounds_from_the_start"].boolOr(false) && !r.data.has("bars") && r.data["mode"].str() == "read_only");
    }
    {
        const ToolResult r = listened(file, now, { true, "", {} });
        const Json& b = r.more;
        CHECK(b.items().size() == 2 && b.items()[0]["text"].str() == "The bars:" && r.data["message"].str().find("then you have not heard it") != std::string::npos);
        const std::vector<int16_t> s = samplesOf(b.items()[1]);
        CHECK(s.size() == 48000 && std::fabs(peakOf(s) - 0.5) < 0.005);
    }
    {
        // Against an earlier one that was 6 dB softer: what is given is equally loud, what is said is not.
        const ToolResult r = listened(file, now, { true, "D:/was.wav", tone(440, 0.25, 2) });
        const std::vector<Json>& b = r.more.items();
        CHECK(b.size() == 4 && b[0]["text"].str() == "A, the earlier one:" && b[2]["text"].str() == "B, the bars now:");
        CHECK(std::fabs(peakOf(samplesOf(b[1])) - 0.25) < 0.005 && std::fabs(peakOf(samplesOf(b[3])) - 0.25) < 0.005);
        CHECK(r.data["message"].str().starts_with("It is 6.0 LU louder than the earlier one.") && r.data["difference"]["louder_by_lu"].numberOr(0) == 6);
        CHECK(r.data["difference"]["tone_db_when_equally_loud"]["500 Hz"].numberOr(9) == 0 && r.data["against"]["file"].str() == "D:/was.wav" && r.data["against"]["measured"]["peak_db"].numberOr(0) == -12);
        const ToolResult deaf = listened(file, now, { false, "D:/was.wav", tone(440, 0.25, 2) });
        CHECK(deaf.more.items().empty() && deaf.data["message"].str().starts_with("It is 6.0 LU louder") && deaf.data["message"].str().find("not heard anything") != std::string::npos);
        const ToolResult none = listened(file, tone(440, 0, 1), { true, "D:/was.wav", now });
        CHECK(none.data["message"].str() == "The two were not compared: the second is silent. These bars are silent, so there is nothing to hear." && none.data["measured"].dump() == "{\"silent\":true}" && none.more.items().empty() && !none.data["sound"].boolOr(true));
        const Json odd = json("{\"stopped_playing\":true,\"tracks\":[{\"name\":\"Kick\"},{\"name\":\"Pad\",\"silent_because\":\"it is muted\"}]}");
        const Json alone = json("{\"tracks\":[{\"name\":\"Kick\",\"octaves_above_notes\":-1}]}"), three = json("{\"tracks\":[{\"name\":\"Box\",\"octaves_above_notes\":2},{\"name\":\"Pad\",\"octaves_above_notes\":0},{\"name\":\"Bass\",\"octaves_above_notes\":-1}]}");
        CHECK(listened(alone, tone(440, 0.5, 1), {}).data["message"].str() == "Against its written notes Kick sounds 1 octave lower. You have not heard anything: these are measurements.");
        CHECK(listened(three, tone(440, 0.5, 1), {}).data["message"].str().find("Against its written notes Box sounds 2 octaves higher, Bass sounds 1 octave lower. ") != std::string::npos);
        CHECK(listened(odd, tone(440, 1, 1), {}).data["message"].str() == "Cubase was playing and has stopped for it: tell the user. "
              "\"measured\" is all of them together, \"tracks\" has each by itself. Silent in Cubase now: Pad (it is muted). Together they peak at 0 dB or above: that is their plain sum, not the mix. You have not heard anything: these are measurements.");
    }
    {
        Sound s = tone(1000, 0, 3.5, 0.5);          // hits on bar 9 beat 1.5, bar 10 beat 1 (a little early) and beat 2
        Sound hit = tone(1000, 0.5, 0.2, 0.5);      // it dies away: a sound that is cut off is a hit once more
        for (size_t i = 0; i < hit.samples.size(); ++i) hit.samples[i] *= (float)std::exp(-(double)i / 2000);
        for (const double at : { 0.25, 1.995, 2.5 }) std::copy(hit.samples.begin(), hit.samples.end(), s.samples.begin() + (ptrdiff_t)(at * 44100) * 2);
        const Json m = measured(s, file["bars"]);
        CHECK(m["hits_total"].intOr(0) == 3 && m["hits"].dump().starts_with("[[9,1.5],[10,1],[10,2") && !m.has("sounds_from_the_start"));
        CHECK(m["stereo"]["balance_db"].numberOr(0) == -6 && m["stereo"]["correlation"].numberOr(0) == 1 && m["stereo"]["sides_db"].numberOr(0) == -9.5);
    }
    {
        Sound sum;                                  // several tracks together: equally long ones, a mono one goes to both sides
        addSound(sum, Sound{ { 0.25f, 0.5f }, 44100, 1 });
        addSound(sum, Sound{ { 0.5f, 0, 0, -0.25f }, 44100, 2 });
        addSound(sum, Sound{ { 0.125f, 0 }, 44100, 1 });
        CHECK(sum.channels == 2 && (sum.samples == std::vector<float>{ 0.875f, 0.375f, 0.5f, 0.25f }));
        const std::filesystem::path file = std::filesystem::temp_directory_path() / ("cunductor-sum-" + std::to_string(GetCurrentProcessId()) + ".wav");
        const std::optional<Sound> read = writeSound(file.string(), sum) ? readSound(file.string()) : std::nullopt;
        CHECK(read && read->samples == sum.samples && read->sampleRate == 44100 && !writeSound(file.string(), sum));      // never over a file
        std::filesystem::remove(file);
    }
    // What the lower rate cannot hold is gone and does not come back as another tone; a long sound is cut.
    const std::vector<int16_t> high = samplesOf(soundBlock(viewOf(tone(15000, 0.5, 1)))), middle = samplesOf(soundBlock(viewOf(tone(9000, 0.5, 1))));
    CHECK(peakOf({ high.begin() + 100, high.end() - 100 }) < 0.002 && std::fabs(peakOf({ middle.begin() + 100, middle.end() - 100 }) - 0.5) < 0.01);
    const ToolResult longer = listened(file, tone(100, 0.5, 61), { true, "", {} });
    CHECK(samplesOf(longer.more.items()[1]).size() == 60 * 24000 && longer.more.items()[0]["text"].str() == "The bars (first 60 seconds only):");

    for (const char* did : { "unavailable", "recording", "busy", "bad_range", "no_sound", "forgotten", "rendering" })
        CHECK(!listenText(Json::object().set("did", did).set("why", "x")).starts_with("Cubase did not render it"));
    for (const char* did : { "waiting", "shown", "nobody", "gone", "stopped", "forgotten" })
        CHECK(!hearText(Json::object().set("did", did)).starts_with("Nothing is listened to"));
    CHECK(hearText(Json::object().set("did", "waiting").set("hearing", "c3")).find("\"c3\"") != std::string::npos && hearText(Json::object().set("did", "unavailable").set("why", "x")) == "Nothing is listened to: x.");

    // Sound goes with the text alone: a client that prefers structured content would drop it.
    const std::vector<Tool> tools = { { "hear", "Hear", "d", Tool::Effect::Reads, [] { return Json::object(); },
                                        [](const Json&, const Caller&) { return ToolResult{ Json::object().set("message", "m"), false, Json::array().push(textBlock("A:")).push(soundBlock(viewOf(tone(440, 0.5, 0.01)))) }; } } };
    Protocol p(tools);
    send(p, "{\"jsonrpc\":\"2.0\",\"id\":0,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2025-06-18\"}}");
    const Json r = send(p, "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"hear\"}}")["result"];
    CHECK(r["content"].items().size() == 3 && r["content"].items()[0]["text"].str() == "{\"message\":\"m\"}" && r["content"].items()[2]["type"].str() == "audio" && !r.has("structuredContent"));
}

// The transport, through real pipes.
static void stream()
{
    HANDLE inRead, inWrite, outRead, outWrite;
    CreatePipe(&inRead, &inWrite, nullptr, 0);
    CreatePipe(&outRead, &outWrite, nullptr, 0);
    std::thread t([&] { run(inRead, outWrite); CloseHandle(outWrite); });
    const char text[] = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\"}\r\n\nnonsense\n"
                        "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"cunductor_context\",\"arguments\":{\"instance\":5}," META "}}\n";
    DWORD n = 0;
    WriteFile(inWrite, text, sizeof text - 1, &n, nullptr);
    CloseHandle(inWrite);
    std::string out;
    char buf[4096];
    while (ReadFile(outRead, buf, sizeof buf, &n, nullptr) && n) out.append(buf, n);
    t.join();
    LineReader r(1 << 20);
    r.feed(out);
    std::string line;
    int lines = 0;
    while (r.next(line) == LineReader::Result::Line) { ++lines; CHECK(Json::parse(line)); }
    CHECK(lines == 3);
    CHECK(out.find("\"id\":1,\"result\":{}") != std::string::npos && out.find("-32700") != std::string::npos);
    CHECK(out.find("bad_argument") != std::string::npos);
}

// Pipes are a client, a console or nothing is a hand; tests/start_ways.py starts the program itself.
static void howItIsStarted()
{
    HANDLE r = nullptr, w = nullptr;
    CreatePipe(&r, &w, nullptr, 0);
    const HANDLE nul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(!openedByHand(r, w) && !openedByHand(nul, w) && !openedByHand(nul, nul) && !openedByHand(nullptr, w));
    CHECK(openedByHand(nullptr, nullptr) && openedByHand(INVALID_HANDLE_VALUE, nullptr));
    for (const HANDLE h : { r, w, nul }) CloseHandle(h);

    const auto text = [](WORD language, WORD sub, bool waits = false) { return byHandText(MAKELANGID(language, sub), waits); };
    const std::wstring english = text(LANG_ENGLISH, SUBLANG_ENGLISH_US), simplified = text(LANG_CHINESE, SUBLANG_CHINESE_SIMPLIFIED), traditional = text(LANG_CHINESE, SUBLANG_CHINESE_TRADITIONAL);
    CHECK(text(LANG_GERMAN, SUBLANG_GERMAN) == english && text(LANG_CHINESE, SUBLANG_CHINESE_HONGKONG) == traditional && text(LANG_CHINESE, SUBLANG_CHINESE_MACAU) == traditional);
    CHECK(simplified != traditional && text(LANG_CHINESE, SUBLANG_CHINESE_SINGAPORE) == simplified && text(LANG_JAPANESE, SUBLANG_DEFAULT).find(L"サーバー") != std::wstring::npos);
    CHECK(english.find(L"key") == std::wstring::npos && text(LANG_ENGLISH, SUBLANG_ENGLISH_US, true).find(L"Press any key") != std::wstring::npos);
}

int examples();         // examples.cpp
int toolList();         // tool_list.cpp

int main()
{
    howItIsStarted();
    legacy();
    modern();
    malformed();
    choosing();
    texts();
    wrongArguments();
    taskTools();
    rounds();
    listening();
    spectrumTests();
    octaves(checks, failures);
    stream();
    failures += examples();
    failures += toolList();
    printf("helper: %d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
