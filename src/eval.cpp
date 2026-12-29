// eval.cpp — tapered evaluation.
//
// Terms, in the order they are accumulated:
//   1. material + piece-square tables (tapered mg/eg),
//   2. pawn structure: doubled, isolated, passed and connected passed pawns,
//   3. mobility of knights, bishops and rooks.
// Everything is evaluated with bitboards and compile-time mask tables: no
// allocation, no square loops beyond the pieces that are actually on the
// board.
//
// Tables are stored "a8-first" (index 0 = a8). For a white piece on `sq`
// the table index is flipSquare(sq); for a black piece it is `sq` itself,
// which mirrors the position correctly.
//
// The game phase (0..24) is derived from the non-pawn material on the
// board: N=1, B=1, R=2, Q=4. The final score interpolates linearly:
//     score = (mg * phase + eg * (24 - phase)) / 24
#include "eval.hpp"

#include "bitboard.hpp"
#include "magic.hpp"

namespace idk {
namespace {

// Piece-square tables, a8-first order.
constexpr int kPawnMG[64] = {
     0,  0,  0,  0,  0,  0,  0,  0,
    50, 50, 50, 50, 50, 50, 50, 50,
    10, 10, 20, 30, 30, 20, 10, 10,
     5,  5, 10, 25, 25, 10,  5,  5,
     0,  0,  0, 20, 20,  0,  0,  0,
     5, -5,-10,  0,  0,-10, -5,  5,
     5, 10, 10,-20,-20, 10, 10,  5,
     0,  0,  0,  0,  0,  0,  0,  0,
};
constexpr int kPawnEG[64] = {
     0,  0,  0,  0,  0,  0,  0,  0,
    50, 50, 50, 50, 50, 50, 50, 50,
    30, 30, 30, 30, 30, 30, 30, 30,
    20, 20, 20, 20, 20, 20, 20, 20,
    10, 10, 10, 10, 10, 10, 10, 10,
     5,  5,  5,  5,  5,  5,  5,  5,
     0,  0,  0,  0,  0,  0,  0,  0,
     0,  0,  0,  0,  0,  0,  0,  0,
};
constexpr int kKnightMG[64] = {
    -50,-40,-30,-30,-30,-30,-40,-50,
    -40,-20,  0,  0,  0,  0,-20,-40,
    -30,  0, 10, 15, 15, 10,  0,-30,
    -30,  5, 15, 20, 20, 15,  5,-30,
    -30,  0, 15, 20, 20, 15,  0,-30,
    -30,  5, 10, 15, 15, 10,  5,-30,
    -40,-20,  0,  5,  5,  0,-20,-40,
    -50,-40,-30,-30,-30,-30,-40,-50,
};
constexpr int kKnightEG[64] = {
    -30,-20,-10,-10,-10,-10,-20,-30,
    -20,-10,  0,  0,  0,  0,-10,-20,
    -10,  0, 10, 10, 10, 10,  0,-10,
    -10,  0, 10, 15, 15, 10,  0,-10,
    -10,  0, 10, 15, 15, 10,  0,-10,
    -10,  0, 10, 10, 10, 10,  0,-10,
    -20,-10,  0,  5,  5,  0,-10,-20,
    -30,-20,-10,-10,-10,-10,-20,-30,
};
constexpr int kBishopMG[64] = {
    -20,-10,-10,-10,-10,-10,-10,-20,
    -10,  0,  0,  0,  0,  0,  0,-10,
    -10,  0,  5, 10, 10,  5,  0,-10,
    -10,  5,  5, 10, 10,  5,  5,-10,
    -10,  0, 10, 10, 10, 10,  0,-10,
    -10, 10, 10, 10, 10, 10, 10,-10,
    -10,  5,  0,  0,  0,  0,  5,-10,
    -20,-10,-10,-10,-10,-10,-10,-20,
};
constexpr int kBishopEG[64] = {
    -10, -5, -5, -5, -5, -5, -5,-10,
     -5,  0,  0,  0,  0,  0,  0, -5,
     -5,  0,  5,  5,  5,  5,  0, -5,
     -5,  0,  5, 10, 10,  5,  0, -5,
     -5,  0,  5, 10, 10,  5,  0, -5,
     -5,  0,  5,  5,  5,  5,  0, -5,
     -5,  0,  0,  0,  0,  0,  0, -5,
    -10, -5, -5, -5, -5, -5, -5,-10,
};
constexpr int kRookMG[64] = {
     0,  0,  0,  0,  0,  0,  0,  0,
     5, 10, 10, 10, 10, 10, 10,  5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
     0,  0,  0,  5,  5,  0,  0,  0,
};
constexpr int kRookEG[64] = {
     0,  0,  0,  0,  0,  0,  0,  0,
     0,  0,  0,  0,  0,  0,  0,  0,
     0,  0,  0,  0,  0,  0,  0,  0,
     0,  0,  0,  0,  0,  0,  0,  0,
     0,  0,  0,  0,  0,  0,  0,  0,
     0,  0,  0,  0,  0,  0,  0,  0,
     0,  0,  0,  0,  0,  0,  0,  0,
     0,  0,  0,  0,  0,  0,  0,  0,
};
constexpr int kQueenMG[64] = {
    -20,-10,-10, -5, -5,-10,-10,-20,
    -10,  0,  0,  0,  0,  0,  0,-10,
    -10,  0,  5,  5,  5,  5,  0,-10,
     -5,  0,  5,  5,  5,  5,  0, -5,
      0,  0,  5,  5,  5,  5,  0, -5,
    -10,  5,  5,  5,  5,  5,  0,-10,
    -10,  0,  5,  0,  0,  0,  0,-10,
    -20,-10,-10, -5, -5,-10,-10,-20,
};
constexpr int kQueenEG[64] = {
    -10, -5, -5, -5, -5, -5, -5,-10,
     -5,  0,  0,  0,  0,  0,  0, -5,
     -5,  0,  5,  5,  5,  5,  0, -5,
     -5,  0,  5,  5,  5,  5,  0, -5,
     -5,  0,  5,  5,  5,  5,  0, -5,
     -5,  0,  5,  5,  5,  5,  0, -5,
     -5,  0,  0,  0,  0,  0,  0, -5,
    -10, -5, -5, -5, -5, -5, -5,-10,
};
constexpr int kKingMG[64] = {
    -30,-40,-40,-50,-50,-40,-40,-30,
    -30,-40,-40,-50,-50,-40,-40,-30,
    -30,-40,-40,-50,-50,-40,-40,-30,
    -30,-40,-40,-50,-50,-40,-40,-30,
    -20,-30,-30,-40,-40,-30,-30,-20,
    -10,-20,-20,-20,-20,-20,-20,-10,
     20, 20,  0,  0,  0,  0, 20, 20,
     20, 30, 10,  0,  0, 10, 30, 20,
};
constexpr int kKingEG[64] = {
    -50,-40,-30,-20,-20,-30,-40,-50,
    -30,-20,-10,  0,  0,-10,-20,-30,
    -30,-10, 20, 30, 30, 20,-10,-30,
    -30,-10, 30, 40, 40, 30,-10,-30,
    -30,-10, 30, 40, 40, 30,-10,-30,
    -30,-10, 20, 30, 30, 20,-10,-30,
    -30,-30,  0,  0,  0,  0,-30,-30,
    -50,-30,-30,-30,-30,-30,-30,-50,
};

const int* const kPstMG[6] = {kPawnMG, kKnightMG, kBishopMG, kRookMG, kQueenMG, kKingMG};
const int* const kPstEG[6] = {kPawnEG, kKnightEG, kBishopEG, kRookEG, kQueenEG, kKingEG};

// Phase weights: N=1, B=1, R=2, Q=4 (maximum 24).
constexpr int kPhaseWeight[6] = {0, 1, 1, 2, 4, 0};
constexpr int kMaxPhase = 24;

// ---------------------------------------------------------------------------
// Pawn-structure and mobility constants.
//
// Every value below is a plain tuning knob: they are centipawn weights, all
// in the same range as the piece-square tables above, and none of them takes
// part in any correctness check. Adjust them with a SPSA/local-search run;
// the ordering of the terms matters more than their exact size.
// ---------------------------------------------------------------------------

// Doubled pawns: charged once per extra pawn on the same file.
constexpr int kDoubledMG = -8;
constexpr int kDoubledEG = -18;

// Isolated pawns: no friendly pawn on either neighbouring file, per pawn.
constexpr int kIsolatedMG = -10;
constexpr int kIsolatedEG = -16;

// Passed pawns, indexed by the pawn's own rank counted from its home rank
// (white: rankOf(sq); black: 7 - rankOf(sq)). Index 0 is the back rank, where
// no pawn can stand, and index 7 is unreachable because the pawn promotes.
// The endgame weight grows much faster than the middlegame one: a passed pawn
// is worth little while the board is full and a lot once pieces come off.
constexpr int kPassedMG[8] = {0, 2, 6, 14, 28, 52, 90, 0};
constexpr int kPassedEG[8] = {0, 8, 18, 38, 70, 115, 175, 0};

// Extra bonus for each member of a pair of connected passed pawns: adjacent
// files and the same or an adjacent rank.
constexpr int kConnectedPassedMG = 8;
constexpr int kConnectedPassedEG = 16;

// Mobility: centipawns per reachable square, indexed by piece type. Only
// knights, bishops and rooks are scored; the queen and king entries stay 0
// and are skipped entirely (see addMobility).
constexpr int kMobilityMG[6] = {0, 4, 5, 3, 0, 0};
constexpr int kMobilityEG[6] = {0, 4, 5, 4, 0, 0};

// ---------------------------------------------------------------------------
// Compile-time bitboard masks. All of them are plain tables in .rodata, so
// evaluation never allocates and never walks a list of squares twice.
// ---------------------------------------------------------------------------

constexpr Bitboard kFileABB = 0x0101010101010101ULL;
constexpr Bitboard kFileHBB = 0x8080808080808080ULL;

constexpr Bitboard fileBB(int file) { return kFileABB << file; }
constexpr Bitboard rankBB(int rank) { return 0xFFULL << (8 * rank); }

// Files immediately left and right of `file` (empty on the board edges).
constexpr Bitboard adjacentFileBB(int file) {
    return (file > 0 ? fileBB(file - 1) : 0ULL) | (file < 7 ? fileBB(file + 1) : 0ULL);
}

// Ranks strictly ahead of `rank` from `color`'s point of view.
constexpr Bitboard aheadRankBB(int color, int rank) {
    Bitboard mask = 0;
    if (color == WHITE) {
        for (int r = rank + 1; r <= 7; ++r) mask |= rankBB(r);
    } else {
        for (int r = rank - 1; r >= 0; --r) mask |= rankBB(r);
    }
    return mask;
}

// Squares that must be free of enemy pawns for the pawn on `sq` to be passed:
// its own file plus both neighbouring files, everything ahead of it.
constexpr Bitboard passedPawnMask(int color, Square sq) {
    const int file = sq & 7;
    const int rank = sq >> 3;
    return (fileBB(file) | adjacentFileBB(file)) & aheadRankBB(color, rank);
}

// Squares holding a passed pawn that is "connected" to the one on `sq`:
// neighbouring files, same rank or one rank off.
constexpr Bitboard connectedPassedMask(Square sq) {
    const int file = sq & 7;
    const int rank = sq >> 3;
    Bitboard ranks = 0;
    for (int r = rank - 1; r <= rank + 1; ++r)
        if (r >= 0 && r <= 7) ranks |= rankBB(r);
    return adjacentFileBB(file) & ranks;
}

struct SquareMasks {
    Bitboard passed[2][64];
    Bitboard connected[64];
    Bitboard file[8];
    Bitboard adjacentFile[8];
};

constexpr SquareMasks buildSquareMasks() {
    SquareMasks m{};
    for (int sq = 0; sq < 64; ++sq) {
        m.passed[WHITE][sq] = passedPawnMask(WHITE, sq);
        m.passed[BLACK][sq] = passedPawnMask(BLACK, sq);
        m.connected[sq] = connectedPassedMask(sq);
    }
    for (int f = 0; f < 8; ++f) {
        m.file[f] = fileBB(f);
        m.adjacentFile[f] = adjacentFileBB(f);
    }
    return m;
}

constexpr SquareMasks kMasks = buildSquareMasks();

// Set of squares attacked by `color`'s pawns. A pawn on the a-file has no
// left capture and a pawn on the h-file no right capture, so those source
// files are masked off before shifting; the shifts themselves then stay
// inside the board.
inline Bitboard pawnAttackSet(Bitboard pawns, int color) {
    if (color == WHITE)
        return ((pawns & ~kFileHBB) << 9) | ((pawns & ~kFileABB) << 7);
    return ((pawns & ~kFileHBB) >> 7) | ((pawns & ~kFileABB) >> 9);
}

// Mobility of one piece type. `attackArea` already excludes own pieces and
// squares covered by enemy pawns. The piece type is a template parameter so
// that its weights are compile-time constants and an unscored piece type is
// optimised away completely.
template <int piece, typename AttackFn>
inline void addMobility(const Board& board, int color, Bitboard attackArea,
                        Bitboard occupancy, AttackFn attacks, int& mg, int& eg) {
    constexpr int mgWeight = kMobilityMG[piece];
    constexpr int egWeight = kMobilityEG[piece];
    if (mgWeight == 0 && egWeight == 0) return;
    int total = 0;
    for (BitIterator it(board.pieces[color][piece]); it;)
        total += popcount(attacks(it.next(), occupancy) & attackArea);
    const int sign = (color == WHITE) ? 1 : -1;
    mg += sign * mgWeight * total;
    eg += sign * egWeight * total;
}

}  // namespace

int evaluate(const Board& board) {
    int phase = 0;
    for (int c = 0; c < 2; ++c)
        for (int p = 0; p < 6; ++p)
            phase += kPhaseWeight[p] * popcount(board.pieces[c][p]);
    // Promoted pieces can make the raw phase exceed the initial maximum.
    if (phase > kMaxPhase) phase = kMaxPhase;

    int mg = 0, eg = 0;

    // ---- Material and piece-square tables ----
    for (int c = 0; c < 2; ++c) {
        const int sign = (c == WHITE) ? 1 : -1;
        for (int p = 0; p < 6; ++p) {
            const int value = kPieceValue[p];
            for (BitIterator it(board.pieces[c][p]); it;) {
                const Square sq = it.next();
                const int idx = (c == WHITE) ? flipSquare(sq) : sq;
                mg += sign * (value + kPstMG[p][idx]);
                eg += sign * (value + kPstEG[p][idx]);
            }
        }
    }

    const Bitboard pawns[2] = {board.pieces[WHITE][PAWN], board.pieces[BLACK][PAWN]};
    Bitboard passed[2] = {0, 0};

    // ---- Pawn structure ----
    for (int c = 0; c < 2; ++c) {
        const int sign = (c == WHITE) ? 1 : -1;
        const int them = opposite(c);
        const Bitboard own = pawns[c];

        // Doubled and isolated pawns, one pass over the eight file masks.
        // A file is doubled when it holds more than one own pawn and isolated
        // when neither neighbouring file holds any; both are a mask AND plus a
        // popcount, with no per-pawn work.
        for (int f = 0; f < 8; ++f) {
            const Bitboard onFile = own & kMasks.file[f];
            if (onFile == 0) continue;
            const int count = popcount(onFile);
            if (count > 1) {
                mg += sign * kDoubledMG * (count - 1);
                eg += sign * kDoubledEG * (count - 1);
            }
            if ((own & kMasks.adjacentFile[f]) == 0) {
                mg += sign * kIsolatedMG * count;
                eg += sign * kIsolatedEG * count;
            }
        }

        // Passed pawns: no enemy pawn on the same or a neighbouring file in
        // front of the pawn. One mask lookup plus one AND per own pawn.
        for (BitIterator it(own); it;) {
            const Square sq = it.next();
            if ((kMasks.passed[c][sq] & pawns[them]) != 0) continue;
            passed[c] |= bit(sq);
            const int rank = (c == WHITE) ? rankOf(sq) : 7 - rankOf(sq);
            mg += sign * kPassedMG[rank];
            eg += sign * kPassedEG[rank];
        }
    }

    // Connected passed pawns need the complete passed set of a colour, so they
    // are scored in a second pass that only runs over passed pawns.
    for (int c = 0; c < 2; ++c) {
        if (passed[c] == 0) continue;
        const int sign = (c == WHITE) ? 1 : -1;
        for (BitIterator it(passed[c]); it;) {
            const Square sq = it.next();
            if ((passed[c] & kMasks.connected[sq]) == 0) continue;
            mg += sign * kConnectedPassedMG;
            eg += sign * kConnectedPassedEG;
        }
    }

    // ---- Mobility ----
    const Bitboard pawnAttacks[2] = {pawnAttackSet(pawns[WHITE], WHITE),
                                     pawnAttackSet(pawns[BLACK], BLACK)};
    for (int c = 0; c < 2; ++c) {
        // Squares a piece may count as mobile: not occupied by a friendly
        // piece and not attacked by an enemy pawn (a piece traded for a pawn
        // there is normally a loss). Sliders still see the full occupancy, so
        // blocked files and diagonals correctly read as immobile.
        const Bitboard area = ~board.occupied[c] & ~pawnAttacks[opposite(c)];
        addMobility<KNIGHT>(board, c, area, 0,
                            [](Square sq, Bitboard) { return knightAttacks(sq); }, mg, eg);
        addMobility<BISHOP>(board, c, area, board.all,
                            [](Square sq, Bitboard occ) { return bishopAttacks(sq, occ); }, mg, eg);
        addMobility<ROOK>(board, c, area, board.all,
                          [](Square sq, Bitboard occ) { return rookAttacks(sq, occ); }, mg, eg);
    }

    // Tapered interpolation between middlegame and endgame.
    return (mg * phase + eg * (kMaxPhase - phase)) / kMaxPhase;
}

}  // namespace idk
