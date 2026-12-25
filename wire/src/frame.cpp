#include "cunductor/frame.h"

namespace cunductor {

LineReader::Result LineReader::next(std::string& line)
{
    for (;;) {
        size_t end = buffer_.find('\n', scanned_);
        if (end == std::string::npos) {
            if (skipping_) {
                buffer_.clear();
                scanned_ = 0;
                return Result::NeedMore;
            }
            scanned_ = buffer_.size();
            if (buffer_.size() <= max_) return Result::NeedMore;
            buffer_.clear();
            scanned_ = 0;
            skipping_ = true;
            return Result::TooLong;
        }
        scanned_ = 0;
        if (skipping_) {
            skipping_ = false;
            buffer_.erase(0, end + 1);
            continue;
        }
        bool tooLong = end > max_;
        line.assign(buffer_, 0, tooLong ? 0 : end);
        buffer_.erase(0, end + 1);
        if (tooLong) return Result::TooLong;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        return Result::Line;
    }
}

} // namespace cunductor
