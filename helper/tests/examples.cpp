// Every example in the text of a tool, of a kind of step or of an argument goes through the check a client's call goes through: a
// model copies them as they stand.
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <utility>

#include "arguments.h"
#include "target.h"
#include "tool.h"

using namespace cunductor;
using namespace cunductor::helper;

namespace {

int checked = 0, bad = 0;

void wrong(const std::string& where, const std::string& example, const std::string& why)
{
    ++bad;
    printf("FAILED example in %s: %s\n    %s\n", where.c_str(), example.c_str(), why.c_str());
}

// From the bracket at `from` to the one that closes it.
std::string bracketed(const std::string& text, size_t from)
{
    int open = 0;
    bool quoted = false;
    for (size_t i = from; i < text.size(); ++i) {
        const char c = text[i];
        if (quoted && c == '\\') ++i;
        else if (c == '"') quoted = !quoted;
        else if (!quoted && (c == '{' || c == '[')) ++open;
        else if (!quoted && (c == '}' || c == ']') && !--open) return text.substr(from, i + 1 - from);
    }
    return {};
}

// `value` where `property` is asked for.
std::string misfit(const Json& property, const Json& value)
{
    return argumentError(Json::object().set("properties", Json::object().set("x", property)), Json::object().set("x", value));
}
bool fits(const Json& property, const Json& value)
{
    return misfit(property, value).empty() || (property["items"].isObject() && misfit(property["items"], value).empty());
}

// The shape of a bent segment, which is an entry of a point: [0.5, 0.5].
bool isShape(const std::string& text, const Json& list)
{
    const auto part = [](const Json& v) { return v.isNumber() && v.numberOr(-1) >= 0 && v.numberOr(-1) <= 1; };
    return text.find("bent segment") != std::string::npos && list.items().size() == 2 && part(list.items()[0]) && part(list.items()[1]);
}

// "event" is a-.. and never e-..
std::string wrongId(const Json& j)
{
    static const std::map<std::string, char> kIds = { { "event", 'a' }, { "events", 'a' }, { "with", 'a' }, { "track", 't' }, { "tracks", 't' },
                                                      { "part", 'm' }, { "parts", 'm' }, { "plugin", 'p' } };
    for (const Json::Member& m : j.members()) {
        const auto id = kIds.find(m.first);
        const auto isOther = [&](const Json& v) { return v.isString() && v.str()[0] != '$' && !v.str().starts_with(std::string(1, id->second) + '-'); };
        if (id != kIds.end() && isOther(m.second)) return '"' + m.first + "\" is " + id->second + "-...";
        if (id != kIds.end() && m.second.isArray())
            for (const Json& v : m.second.items())
                if (isOther(v)) return '"' + m.first + "\" are " + id->second + "-...";
        if (std::string why = wrongId(m.second); !why.empty()) return why;
    }
    if (j.isArray())
        for (const Json& v : j.items())
            if (std::string why = wrongId(v); !why.empty()) return why;
    return {};
}

// `owner`: what the text stands in, a schema with "properties"; `property`: the argument it describes, or null.
void read(const std::string& where, const std::string& text, const Json& owner, const Json& property, const Json& steps)
{
    for (size_t i = 0; i < text.size(); ++i) {
        if (text.compare(i, 4, "-...") == 0 && i && (i < 2 || !isalnum((unsigned char)text[i - 2]))) {
            ++checked;
            if (std::string("tpmasi").find(text[i - 1]) == std::string::npos) wrong(where, text.substr(i - 1, 5), "No tool gives ids of that form.");
        }
        if (text[i] != '{' && text[i] != '[') continue;
        const std::string example = bracketed(text, i);
        const std::optional<Json> j = Json::parse(example);
        std::string why;
        if (text[i] == '{') {
            if (!j) why = "It is no JSON.";
            else if (j->has("kind")) why = argumentError(steps, *j);
            else if (why = argumentError(owner, *j); !why.empty() && !property.isNull() && fits(property, *j)) why.clear();
            if (j && why.empty()) why = wrongId(*j);
        } else {
            if (!j) continue;           // [bar, beat] says what goes there
            // "name": [..] is that argument, else it is the one that is described.
            Json meant = property;
            if (const size_t end = text.find_last_not_of(' ', i - 1); i > 3 && text[end] == ':' && text[end - 1] == '"') {
                const size_t start = text.rfind('"', end - 2);
                meant = owner["properties"][text.substr(start + 1, end - start - 2)];
            }
            if (meant.isNull() || meant["type"].str() != "array") { i += example.size() - 1; continue; }
            if (!fits(meant, *j) && !isShape(text, *j)) why = misfit(meant, *j);
        }
        ++checked;
        if (!why.empty()) wrong(where, example, why);
        i += example.empty() ? 0 : example.size() - 1;
    }
}

void readAll(const std::string& where, const Json& schema, const Json& steps)
{
    read(where, schema["description"].str(), schema, Json(), steps);
    for (const Json& one : schema["anyOf"].items()) readAll(where + ' ' + one["properties"]["kind"]["enum"].items()[0].str(), one, steps);
    for (const Json::Member& p : schema["properties"].members()) {
        read(where + " \"" + p.first + '"', p.second["description"].str(), schema, p.second, steps);
        for (const Json* inner : { &p.second, &p.second["items"] })
            if (inner->has("properties") || inner->has("anyOf")) readAll(where + " \"" + p.first + '"', without(*inner, "description"), steps);
    }
}

} // namespace

// How many are wrong.
int examples()
{
    Json steps;
    for (const Tool& t : allTools())
        if (std::string(t.name) == "cunductor_task") steps = t.fullSchema()["properties"]["steps"]["items"];
    // It finds what was wrong once.
    const auto finds = [&](const char* text) {
        const int before = std::exchange(bad, 0);
        read("itself", text, Json(), Json(), steps);
        return std::exchange(bad, before) > 0;
    };
    printf("The next three are wrong on purpose:\n");
    const bool sees = finds("{\"kind\":\"part.create\",\"track\":\"$clap\",\"bar\":1,\"bars\":1,\"notes\":[[2,0.25,\"C3\",100]]}") && finds("the id (e-..., from a tool)") && finds("{\"kind\":\"audio.cut\",\"event\":\"e-1\",\"bar\":9}");
    checked = 0;
    for (const Tool& t : allTools()) {
        const Json schema = t.fullSchema ? t.fullSchema() : t.inputSchema();
        read(t.name, t.description, schema, Json(), steps);
        readAll(t.name, schema, steps);
    }
    printf("examples: %d checked, %d wrong\n", checked, bad);
    return bad + !sees + !(checked > 60);
}
