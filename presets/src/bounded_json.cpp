#include "bounded_json.h"

#include <vector>

namespace cunductor::presets {
namespace {

// The largest preset seen holds 15,300 values, its largest object 781 members.
constexpr size_t kMaxValues = 200'000;
constexpr size_t kMaxMembers = 4096;    // the parser looks for each key among those before it
constexpr size_t kMaxDepth = 64;        // the parser's own

// Walks over the text by its brackets, commas and strings only; whether it is JSON is the parser's business.
class Outline {
public:
    explicit Outline(std::string_view text) : s_(text) {}

    // Runs to the end or to the outer member `stop`; false = a limit is passed.
    bool walk(std::string_view stop = {})
    {
        for (; i_ < s_.size(); ++i_) {
            switch (s_[i_]) {
            case '"': {
                size_t from = i_ + 1;
                if (!skipString()) return true;
                if (!stop.empty() && open_.size() == 1 && keyNext_ && s_.substr(from, i_ - from) == stop) {
                    stopped_ = true;
                    return true;
                }
                keyNext_ = false;
                break;
            }
            case '{': case '[':
                if (open_.size() == kMaxDepth) return refuse("it is nested too deep");
                open_.push_back({ s_[i_] == '{', 1 });
                if (!count()) return false;
                keyNext_ = s_[i_] == '{';
                if (open_.size() == 1) lastEnd_ = i_ + 1;
                break;
            case '}': case ']':
                if (!open_.empty()) open_.pop_back();
                keyNext_ = false;
                break;
            case ',':
                if (!count()) return false;
                if (!open_.empty()) {
                    if (open_.back().object && ++open_.back().members > kMaxMembers) return refuse("an object has too many members");
                    keyNext_ = open_.back().object;
                }
                if (open_.size() == 1) lastEnd_ = i_;
                break;
            }
        }
        return true;
    }
    bool stopped() const { return stopped_; }
    std::string_view before() const { return s_.substr(0, lastEnd_); }  // the outer members before the one it stopped at
    const char* error() const { return error_; }

private:
    struct Level { bool object; size_t members; };

    bool refuse(const char* why) { error_ = why; return false; }
    bool count() { return ++values_ <= kMaxValues || refuse("it holds too many values"); }
    bool skipString()       // from the opening to the closing quote
    {
        for (++i_; i_ < s_.size(); ++i_) {
            if (s_[i_] == '\\') ++i_;
            else if (s_[i_] == '"') return true;
        }
        return false;
    }

    std::string_view s_;
    size_t i_ = 0, values_ = 0, lastEnd_ = 0;
    std::vector<Level> open_;
    bool keyNext_ = false, stopped_ = false;
    const char* error_ = "";
};

} // namespace

std::optional<Json> parseBounded(std::string_view text, std::string* error)
{
    Outline outline(text);
    if (!outline.walk()) {
        if (error) *error = outline.error();
        return std::nullopt;
    }
    return Json::parse(text, error);
}

std::optional<Json> parseUntil(std::string_view text, std::string_view stop)
{
    Outline outline(text);
    if (!outline.walk(stop) || !outline.stopped()) return std::nullopt;
    return Json::parse(std::string(outline.before()) + "}");
}

} // namespace cunductor::presets
