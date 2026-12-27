// bitboard.hpp — small helpers for 64-bit bitboards (C++20 <bit>).
#pragma once

#include <bit>

#include "types.hpp"

namespace idk {

inline Bitboard bit(Square sq) { return 1ULL << sq; }
inline int popcount(Bitboard bb) { return std::popcount(bb); }
inline Square lsb(Bitboard bb) { return std::countr_zero(bb); }
inline Square msb(Bitboard bb) { return 63 - std::countl_zero(bb); }

// Iterate over set bits: `while (auto it = BitIterator(bb)) { Square sq = it.next(); ... }`
struct BitIterator {
    Bitboard bb;
    explicit BitIterator(Bitboard b) : bb(b) {}
    explicit operator bool() const { return bb != 0; }
    Square next() {
        Square sq = std::countr_zero(bb);
        bb &= bb - 1;
        return sq;
    }
};

}  // namespace idk
