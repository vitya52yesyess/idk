// board.hpp — board representation, FEN, move generation, make/unmake,
// Zobrist hashing and draw detection.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "bitboard.hpp"
#include "types.hpp"

namespace idk {

// Castling right bits.
constexpr int CASTLE_WK = 1;
constexpr int CASTLE_WQ = 2;
constexpr int CASTLE_BK = 4;
constexpr int CASTLE_BQ = 8;

// Maximum number of pseudo-legal moves in any position is 218.
constexpr int MAX_MOVES = 256;

struct Undo {
    Move move;
    int captured = NONE;
    int castling = 0;
    int ep = -1;
    int halfmove = 0;
    uint64_t key = 0;
};

class Board {
   public:
    Bitboard pieces[2][6] = {};
    Bitboard occupied[2] = {};
    Bitboard all = 0;
    int side = WHITE;
    int castling = 0;
    int ep = -1;  // en passant target square, or -1
    int halfmove = 0;
    int fullmove = 1;
    uint64_t key = 0;

    std::vector<Undo> history;            // undo stack (make/unmake)
    std::vector<uint64_t> gameHistory;    // position keys, for repetition

    void reset();
    void setStartPos();
    bool setFEN(const std::string& fen);
    std::string toFEN() const;
    std::string toString() const;  // pretty-printed diagram

    Square kingSquare(int color) const { return lsb(pieces[color][KING]); }
    bool isSquareAttacked(Square sq, int byColor) const;
    bool inCheck(int color) const { return isSquareAttacked(kingSquare(color), opposite(color)); }

    // Pseudo-legal move generation. If capturesOnly is true, only captures
    // and promotions are generated (used by quiescence search).
    int generateMoves(Move* moves, bool capturesOnly = false) const;
    // Legal move generation (pseudo-legal filtered by king safety).
    int generateLegalMoves(Move* moves, bool capturesOnly = false);

    void makeMove(Move m);
    void unmakeMove();

    // Find a legal move by its UCI string ("e2e4", "e7e8q", "e1g1").
    bool parseMove(const std::string& uci, Move& out);

    uint64_t computeKey() const;
    // Whether the current en passant target can be used by a legal capture.
    // This is also used to keep Zobrist keys canonical for repetition detection.
    bool hasLegalEnPassantCapture() const;
    int repetitionCount() const;  // occurrences of the current key
    bool insufficientMaterial() const;
    bool isDraw() const;  // 50-move rule, threefold repetition, dead position
};

void initZobrist();

}  // namespace idk
