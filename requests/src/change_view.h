// What the user sees of one step: a line of a round, in the terms of the panel.
#pragma once
#include <string>

#include "cunductor/panel.h"
#include "cunductor/task_book.h"

namespace cunductor::requests {

// Without id and `opens`.
Change changeOf(const edit::Receipt& r, size_t step);
// Whether it stands in the list: the steps an ended task did not come to are left out.
bool listed(const edit::Receipt& r, size_t step);

} // namespace cunductor::requests
