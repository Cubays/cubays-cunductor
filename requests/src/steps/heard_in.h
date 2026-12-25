// A part of his that a step changes notes in: what is done in one shared copy is done in all of them.
#pragma once
#include <string>

#include "cunductor/step.h"
#include "cunductor/unseen.h"
#include "thing.h"

namespace cunductor::requests {

class HeardIn {
public:
    explicit HeardIn(const Thing& part);        // while the window comes up; a part this task makes has none

    // Before the click, "" = there are none. what: "the notes will be heard"
    Words warning(const Words& what) const;
    // While the task's own edit is open it is not looked at: the edit holds the part too, so Cubase cannot say then, and
    // nobody else can make a copy in between.
    bool asShown(const Thing& part, const SongEdit& edit) const { return part.made || edit.writing() || host::copiesOf(part.handle) == then_; }
    // A copy he has made since is his. Where that could not be read before the click either, he was warned. them: "would lose the notes too"
    edit::Check putBack(const Thing& part, const Words& them) const;

private:
    host::Copies then_{ host::Answer::No, 1 };
};
Words otherCopies();

} // namespace cunductor::requests
