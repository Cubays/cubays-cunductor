// Moving a plug-in to another insert of its channel, and the order of all of them. UI thread.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "cunductor/chain.h"

namespace cunductor::host {

std::string moveMissing();          // "" = inserts can be moved here, else why not
// The plug-in in each insert, 0 = none, up to the last one that is used.
std::vector<uint64_t> insertOrder(uint64_t channel);
// The plug-in `device` goes from insert `from` to insert `to` (both from 0) as when it is dragged: what stands there makes room.
// It stays the same plug-in, with all that hangs on it. crossed (may be null): how many came to the other side of the fader.
ChainWritten moveInsert(uint64_t channel, int from, int to, uint64_t device, bool tryOnly, int* crossed = nullptr);
// All inserts into an order that insertOrder() gave. Never Cubase's Undo of a move: that loads the inserts anew.
ChainWritten orderInserts(uint64_t channel, const std::vector<uint64_t>& order, bool tryOnly);

} // namespace cunductor::host
