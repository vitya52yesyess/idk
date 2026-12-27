// perft.hpp — perft (performance test): counts the leaf nodes of the
// legal move tree. Used to verify move generation correctness.
#pragma once

#include <cstdint>

#include "board.hpp"

namespace idk {

uint64_t perft(Board& board, int depth);

// Prints per-move node counts ("divide") and the total.
uint64_t perftDivide(Board& board, int depth);

}  // namespace idk
