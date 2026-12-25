#include "cunductor/context_message.h"
#include "cunductor/frame.h"
#include "cunductor/json.h"
#include "cunductor/messages.h"

#include <cstdio>

using namespace cunductor;

static int checks = 0, failures = 0;
#define CHECK(x) (++checks, (x) ? 0 : (++failures, printf("FAILED %s:%d  %s\n", __FILE__, __LINE__, #x)))

static std::string round(const char* text)
{
    auto v = Json::parse(text);
    return v ? v->dump() : "(refused)";
}

static void json()
{
    CHECK(round(" { \"b\" : [1, -2.5, true, null], \"a\":\"x\" } ") == "{\"b\":[1,-2.5,true,null],\"a\":\"x\"}");
    CHECK(round("9007199254740993") == "9007199254740993");
    CHECK(round("1e3") == "1000");
    CHECK(round("\"\\u00e9\\ud83c\\udfb9\\n\"") == "\"\xC3\xA9\xF0\x9F\x8E\xB9\\n\"");
    for (const char* bad : { "", "{", "[1,]", "{\"a\":1,}", "01", "1.", "nul", "\"a", "\"\n\"", "\"\\ud800\"", "\"\\x\"", "1 2", "{a:1}", "\"\xC0\xAF\"" })
        CHECK(!Json::parse(bad));
    CHECK(Json::parse(std::string(60, '[') + std::string(60, ']')));
    CHECK(!Json::parse(std::string(5000, '[') + std::string(5000, ']')));
    // A name straight from a project: line breaks must not break the framing, broken bytes must not break the reader.
    std::string line = Json("a\"b\\\r\n\x01\xFF\xE8\xBD\xA8").dump();
    CHECK(line == "\"a\\\"b\\\\\\r\\n\\u0001\xEF\xBF\xBD\xE8\xBD\xA8\"");
    CHECK(Json::parse(line));
    Json o = Json::object();
    o.set("k", 1).set("k", 2);
    CHECK(o.dump() == "{\"k\":2}" && o.has("k") && !o.has("z") && o["z"]["deeper"].isNull());
}

static void frames()
{
    std::string line;
    LineReader r(10);
    r.feed("abc");
    CHECK(r.next(line) == LineReader::Result::NeedMore);
    r.feed("def\r\n\nx");
    CHECK(r.next(line) == LineReader::Result::Line && line == "abcdef");
    CHECK(r.next(line) == LineReader::Result::Line && line.empty());
    CHECK(r.next(line) == LineReader::Result::NeedMore);
    r.feed("\n0123456789\n01234567890\nok\n");
    CHECK(r.next(line) == LineReader::Result::Line && line == "x");
    CHECK(r.next(line) == LineReader::Result::Line && line == "0123456789");
    CHECK(r.next(line) == LineReader::Result::TooLong);
    CHECK(r.next(line) == LineReader::Result::Line && line == "ok");
    r.feed(std::string(25, 'y'));
    CHECK(r.next(line) == LineReader::Result::TooLong);
    r.feed(std::string(25, 'y'));
    CHECK(r.next(line) == LineReader::Result::NeedMore);
    r.feed("y\nback\n");
    CHECK(r.next(line) == LineReader::Result::Line && line == "back");
}

static void messages()
{
    Request q;
    q.op = "context";
    q.waitMs = 1500;
    std::string line = encode(q);
    CHECK(line.back() == '\n' && line.find('\n') == line.size() - 1);
    Request back;
    CHECK(decode(line, back).empty() && back.op == "context" && back.waitMs == 1500);
    CHECK(decode("{\"v\":1,\"op\":\"x\",\"wait_ms\":99999999}", back).empty() && back.waitMs == kMaxWaitMs);
    CHECK(decode("{\"v\":2,\"op\":\"x\"}", back) == code::otherVersion);
    CHECK(decode("{\"op\":\"x\"}", back) == code::badRequest);
    CHECK(decode("{\"v\":1}", back) == code::badRequest);
    CHECK(decode("{\"v\":1,\"op\":\"x\",\"args\":[]}", back) == code::badRequest);
    CHECK(decode("GET / HTTP/1.1", back) == code::badRequest);

    Reply p;
    CHECK(encode(Reply::refused(code::sharingOff)) == "{\"v\":1,\"ok\":false,\"code\":\"sharing_off\"}\n");
    CHECK(decode(encode(Reply::refused(code::busy)), p).empty() && !p.ok && p.code == code::busy);

    ContextMessage c;
    c.selection = "track";
    c.projectName = "Song";
    c.listedTracks = 5;
    c.selectedParts = 40;
    c.parts.push_back({ "m-1", "Verse", "t-1" });
    c.selectedCount = 1;
    c.selected.push_back({ "t-1", "Vox \xE4\xB8\xBB", "audio", 2, true });
    c.inserts.push_back({ "i-1", "Frequency", 3, true, false });
    c.instrument = PluginMessage{ "p-2", "Retrologue" };
    c.pointing = Json::object().set("cursor", Json::array().push(9).push(2.5));
    CHECK(decode(encode(Reply::good(toJson(c))), p).empty() && p.ok);
    ContextMessage d;
    CHECK(fromJson(p.result, d) && d.selected.size() == 1 && d.selected[0].name == c.selected[0].name && d.selected[0].position == 2);
    CHECK(d.inserts.size() == 1 && d.inserts[0].slot == 3 && d.inserts[0].active && !d.inserts[0].bypassed && d.instrument && d.instrument->id == "p-2" && d.listedTracks == 5);
    CHECK(d.selectedParts == 40 && d.parts.size() == 1 && d.parts[0].id == "m-1" && d.parts[0].name == "Verse" && d.parts[0].track == "t-1");
    CHECK(d.pointing.dump() == "{\"cursor\":[9,2.5]}" && !toJson(ContextMessage{}).has("pointing"));
    CHECK(!fromJson(Json("text"), d));
    CHECK(toJson(TrackMessage{ "t", "n", "audio", 0, true })["position"].isNull());
    TrackMessage s{ "t-3", "Stack", "instrument_stack", 4, true, 12, "t-2", true, true, true, true, 3 };
    s.plays = { { "t-4", "One", true }, { "t-5", "Two", false } };
    c.selected = { s, { "t-2", "Folder", "folder", 3, false, 0, {}, false, false, true, false, 0 } };
    ContextMessage e;
    CHECK(fromJson(toJson(c), e) && e.selected.size() == 2 && toJson(e).dump() == toJson(c).dump());
    CHECK(e.selected[0].number == 12 && e.selected[0].folder == "t-2" && e.selected[0].plays.size() == 2 && !e.selected[0].plays[1].on && e.selected[0].holds == 3);
    CHECK(toJson(c.selected[1]).dump() == "{\"id\":\"t-2\",\"name\":\"Folder\",\"type\":\"folder\",\"position\":3,\"enabled\":false,\"closed\":false,\"tracks_in_it\":0}");
    CHECK(pipeName(42) == L"\\\\.\\pipe\\cubays-cunductor-42");
}

int main()
{
    json();
    frames();
    messages();
    printf("wire: %d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
