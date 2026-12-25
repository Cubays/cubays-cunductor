#include "arguments.h"

namespace cunductor::helper {
namespace {

bool fits(const std::string& type, const Json& a)
{
    if (type == "string") return a.isString();
    if (type == "integer") return a.isInt();
    if (type == "number") return a.isNumber();
    if (type == "boolean") return a.isBool();
    if (type == "array") return a.isArray();
    if (type == "object") return a.isObject();
    return true;
}

const char* wordFor(const std::string& type)
{
    return type == "string" ? "text" : type == "integer" ? "a whole number" : type == "number" ? "a number" : type == "boolean" ? "true or false"
         : type == "array" ? "a list" : "an object";
}

std::string choices(const Json& values)
{
    std::string s;
    for (const Json& v : values.items()) s += (s.empty() ? "" : ", ") + v.dump();
    return s;
}

std::string objectError(const Json& schema, const Json& args);

// "" or what is wrong with a plain value or a list in a list: "It must be a list of 5."
std::string itemError(const Json& schema, const Json& a)
{
    const std::string& type = schema["type"].str();
    if (!fits(type, a)) return std::string("It must be ") + wordFor(type) + '.';
    if (!a.isArray()) return {};
    const int64_t size = (int64_t)a.items().size(), least = schema["minItems"].intOr(0), most = schema["maxItems"].intOr(INT64_MAX);
    if (size < least || size > most) return "It has " + std::to_string(size) + " entries instead of " + std::to_string(least) + (least == most ? "" : " or more") + '.';
    for (size_t i = 0; i < a.items().size(); ++i)
        if (const std::string why = itemError(schema["items"], a.items()[i]); !why.empty()) return "Entry " + std::to_string(i + 1) + ": " + why;
    return {};
}

std::string valueError(const std::string& name, const Json& schema, const Json& a)
{
    const std::string quoted = '"' + name + "\" ";
    if (!fits(schema["type"].str(), a)) return quoted + "must be " + wordFor(schema["type"].str()) + ". " + schema["description"].str();
    if (schema["enum"].isArray()) {
        bool known = false;
        for (const Json& v : schema["enum"].items()) known |= v.str() == a.str();
        if (!known) return quoted + "must be one of: " + choices(schema["enum"]) + ".";
    }
    if (a.isObject()) return objectError(schema, a);
    if (!a.isArray() || !schema["items"].isObject()) return {};
    const Json &of = schema["items"], &least = schema["minItems"], &most = schema["maxItems"];
    const int64_t size = (int64_t)a.items().size();
    if (size < least.intOr(0) || size > most.intOr(INT64_MAX)) return quoted + "has " + std::to_string(size) + " entries. " + schema["description"].str();
    const bool object = of["anyOf"].isArray() || of["type"].str() == "object";
    size_t number = 0;
    for (const Json& item : a.items()) {
        ++number;
        std::string why;
        if (object) why = item.isObject() ? objectError(of, item) : "It must be an object.";
        else why = itemError(of, item);
        if (!why.empty()) return "Number " + std::to_string(number) + " in " + quoted + "is wrong. " + why + (object ? "" : ' ' + schema["description"].str());
    }
    return {};
}

std::string objectError(const Json& schema, const Json& args)
{
    if (schema["anyOf"].isArray()) {
        Json kinds = Json::array();
        for (const Json& s : schema["anyOf"].items()) {
            const Json& kind = s["properties"]["kind"]["enum"];
            for (const Json& k : kind.items()) {
                if (args["kind"].isString() && k.str() == args["kind"].str()) return objectError(s, args);
                kinds.push(k);
            }
        }
        return "\"kind\" must be one of: " + choices(kinds) + ".";
    }
    const Json& known = schema["properties"];
    std::string names;
    for (const Json::Member& p : known.members()) names += (names.empty() ? "" : ", ") + p.first;
    for (const Json::Member& a : args.members())
        if (!known.has(a.first)) return "There is no argument of that name. The arguments are: " + names + ".";
    for (const Json& r : schema["required"].items())
        if (args[r.str()].isNull()) return "\"" + r.str() + "\" is missing: " + known[r.str()]["description"].str();
    for (const Json::Member& p : known.members()) {
        if (args[p.first].isNull()) continue;
        if (std::string why = valueError(p.first, p.second, args[p.first]); !why.empty()) return why;
    }
    return {};
}

} // namespace

std::string argumentError(const Json& schema, const Json& args) { return objectError(schema, args); }

} // namespace cunductor::helper
