// magic.hpp — attack tables: magic bitboards for sliders plus
// precomputed knight / king / pawn attacks.
#pragma once

#include "types.hpp"

namespace idk {

// Must be called once at startup (before any move generation).
void initAttackTables();
void initMagic();

// Sliding attacks given the full occupancy bitboard.
Bitboard bishopAttacks(Square sq, Bitboard occupancy);
Bitboard rookAttacks(Square sq, Bitboard occupancy);

// Fixed attacks (independent of occupancy).
Bitboard knightAttacks(Square sq);
Bitboard kingAttacks(Square sq);
Bitboard pawnAttacks(Square sq, int color);

}  // namespace idk
