// Whether what a step has written is in the project, also when he has made something else of it since.
#pragma once
#include <memory>
#include <optional>

#include "thing.h"

namespace cunductor::requests {

class InPlace {
public:
    explicit InPlace(std::shared_ptr<const SongEdit> edit) : edit_(std::move(edit)) {}

    void written() { in_ = true, undone_ = false; }
    void undone() { in_ = false, undone_ = true; }          // with the row of the task
    void putBack(bool went = true) { in_ = !went, undone_ = false; }     // by a row of its own

    // What can be seen now; none = something else is there, and it is as it was before that.
    bool see(std::optional<bool> now)
    {
        if (!now) return still();
        if (*now) undone_ = false;
        else if (in_) undone_ = !edit_->stands();
        return in_ = *now;
    }
    bool still()
    {
        if (undone_ && edit_->stands()) written();          // he has done it again
        return in_;
    }

private:
    const std::shared_ptr<const SongEdit> edit_;
    bool in_ = false, undone_ = false;
};

} // namespace cunductor::requests
