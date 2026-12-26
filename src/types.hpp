// types.hpp — core types: squares, colors, pieces, move encoding.
#pragma once

#include <cstdint>
#include <string>

namespace idk {

// A bitboard is a 64-bit mask; bit `sq` (0..63) represents a square.
// Square numbering: 0 = a1, 1 = b1, ..., 7 = h1, 8 = a2, ..., 63 = h8.
using Bitboard = uint64_t;
using Square = int;

constexpr int WHITE = 0;
constexpr int BLACK = 1;

enum PieceType : int {
    PAWN = 0,
    KNIGHT = 1,
    BISHOP = 2,
    ROOK = 3,
    QUEEN = 4,
    KING = 5,
    NONE = 6,
};

constexpr int MAX_PLY = 128;
constexpr int MATE_SCORE = 100000;
constexpr int INF_SCORE = 200000;

inline int fileOf(Square sq) { return sq & 7; }
inline int rankOf(Square sq) { return sq >> 3; }
inline Square makeSquare(int file, int rank) { return rank * 8 + file; }
// Vertical mirror (rank r <-> 7-r), used to map white squares into
// "a8-first" piece-square tables.
inline Square flipSquare(Square sq) { return sq ^ 56; }
inline int opposite(int color) { return color ^ 1; }

inline std::string squareName(Square sq) {
    std::string s;
    s += static_cast<char>('a' + fileOf(sq));
    s += static_cast<char>('1' + rankOf(sq));
    return s;
}

// Move flags (stored in bits 24..31 of the encoded move).
enum MoveFlag : uint32_t {
    FLAG_NONE = 0u,
    FLAG_CAPTURE = 1u << 24,
    FLAG_DOUBLE_PUSH = 1u << 25,
    FLAG_EN_PASSANT = 1u << 26,
    FLAG_CASTLE_K = 1u << 27,
    FLAG_CASTLE_Q = 1u << 28,
};

// Move encoding (32 bits):
//   bits  0..5   : from square
//   bits  6..11  : to square
//   bits 12..15  : moving piece type
//   bits 16..19  : captured piece type (NONE if not a capture)
//   bits 20..23  : promotion piece type (NONE if not a promotion)
//   bits 24..31  : flags
struct Move {
    uint32_t code = 0;

    Move() = default;
    explicit Move(uint32_t c) : code(c) {}

    static Move make(Square from, Square to, int piece, int captured = NONE,
                     int promotion = NONE, uint32_t flags = FLAG_NONE) {
        return Move(static_cast<uint32_t>(from) |
                    (static_cast<uint32_t>(to) << 6) |
                    (static_cast<uint32_t>(piece) << 12) |
                    (static_cast<uint32_t>(captured) << 16) |
                    (static_cast<uint32_t>(promotion) << 20) | flags);
    }

    Square from() const { return static_cast<Square>(code & 63u); }
    Square to() const { return static_cast<Square>((code >> 6) & 63u); }
    int piece() const { return static_cast<int>((code >> 12) & 15u); }
    int captured() const { return static_cast<int>((code >> 16) & 15u); }
    int promotion() const { return static_cast<int>((code >> 20) & 15u); }
    uint32_t flags() const { return code & 0xFF000000u; }

    bool isCapture() const { return (flags() & FLAG_CAPTURE) != 0u; }
    bool isPromotion() const { return promotion() != NONE; }
    bool isCastle() const { return (flags() & (FLAG_CASTLE_K | FLAG_CASTLE_Q)) != 0u; }
    bool isEnPassant() const { return (flags() & FLAG_EN_PASSANT) != 0u; }
    bool isDoublePush() const { return (flags() & FLAG_DOUBLE_PUSH) != 0u; }
    bool isNull() const { return code == 0; }

    std::string toString() const;  // UCI notation, e.g. "e2e4", "e7e8q"

    bool operator==(const Move& o) const { return code == o.code; }
    bool operator!=(const Move& o) const { return code != o.code; }
};

}  // namespace idk
