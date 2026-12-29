// eval.hpp — static evaluation: material + piece-square tables, pawn
// structure (doubled / isolated / passed / connected passed) and piece
// mobility, with tapered middlegame/endgame interpolation.
#pragma once

#include "board.hpp"

namespace idk {

// Material values in centipawns (king has no material value).
constexpr int kPieceValue[6] = {100, 320, 330, 500, 900, 0};

// Returns the evaluation from White's perspective, in centipawns.
int evaluate(const Board& board);

}  // namespace idk
