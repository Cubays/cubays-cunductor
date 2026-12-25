// Cuts a byte stream into lines: MCP over stdio and the pipe to the mod both send one JSON text per line.
#pragma once
#include <string>
#include <string_view>

namespace cunductor {

class LineReader {
public:
    enum class Result { NeedMore, Line, TooLong };

    explicit LineReader(size_t maxLine) : max_(maxLine) {}
    void feed(std::string_view bytes) { buffer_.append(bytes); }
    // Call until NeedMore. Line: the text without its line end (CR LF is fine). TooLong is reported once per overlong
    // line; the rest of that line is skipped and the next one reads normally.
    Result next(std::string& line);

private:
    size_t max_;
    std::string buffer_;
    size_t scanned_ = 0;
    bool skipping_ = false;
};

} // namespace cunductor
