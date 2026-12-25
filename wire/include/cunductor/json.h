// A small JSON value with a strict parser and a one-line writer. Objects keep the order in which keys were set.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cunductor {

class Json {
public:
    enum class Type { Null, Bool, Int, Double, String, Array, Object };
    using Member = std::pair<std::string, Json>;

    Json() = default;
    Json(bool v) : type_(Type::Bool), bool_(v) {}
    Json(int v) : type_(Type::Int), int_(v) {}
    Json(int64_t v) : type_(Type::Int), int_(v) {}
    Json(double v) : type_(Type::Double), double_(v) {}
    Json(const char* v) : type_(Type::String), string_(v) {}
    Json(std::string v) : type_(Type::String), string_(std::move(v)) {}
    static Json object() { Json j; j.type_ = Type::Object; return j; }
    static Json array() { Json j; j.type_ = Type::Array; return j; }

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isBool() const { return type_ == Type::Bool; }
    bool isInt() const { return type_ == Type::Int; }
    bool isString() const { return type_ == Type::String; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }

    bool boolOr(bool fallback) const { return isBool() ? bool_ : fallback; }
    int64_t intOr(int64_t fallback) const { return isInt() ? int_ : fallback; }
    bool isNumber() const { return isInt() || type_ == Type::Double; }
    double numberOr(double fallback) const { return isInt() ? (double)int_ : type_ == Type::Double ? double_ : fallback; }
    const std::string& str() const { return string_; }                  // "" unless a string
    // Not on a temporary: a loop over f().members() would read freed memory.
    const std::vector<Json>& items() const& { return items_; }
    const std::vector<Member>& members() const& { return members_; }
    const std::vector<Json>& items() const&& = delete;
    const std::vector<Member>& members() const&& = delete;

    // The member, or a null value when there is none (or this is no object), so lookups can be chained.
    const Json& operator[](std::string_view key) const;
    bool has(std::string_view key) const;

    Json& set(std::string key, Json value);     // replaces an existing key; returns *this
    Json& push(Json value);                     // returns *this

    // One line, never a raw line break. Bytes that are not valid UTF-8 are written as U+FFFD.
    std::string dump() const;
    // The whole text must be one value. Nesting deeper than 64 is refused. NULL error is fine.
    static std::optional<Json> parse(std::string_view text, std::string* error = nullptr);

private:
    void write(std::string& out) const;

    Type type_ = Type::Null;
    bool bool_ = false;
    int64_t int_ = 0;
    double double_ = 0;
    std::string string_;
    std::vector<Json> items_;
    std::vector<Member> members_;
};

} // namespace cunductor
