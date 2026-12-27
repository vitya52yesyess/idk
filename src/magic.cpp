// magic.cpp — magic bitboard attack tables.
//
// For every square we precompute a "mask" of the squares that can block a
// slider's rays (the last square of each ray is excluded: its occupancy
// never affects attacks beyond it). A magic number maps the relevant
// occupancy bits to a dense index into a per-square attack table:
//     index = (occupancy & mask) * magic >> (64 - bits)
//
// The magic numbers below were found offline by randomized search with a
// fixed seed (deterministic) and are embedded as constants, so startup
// only fills the tables from the magics — a few milliseconds instead of
// a randomized search. Correctness is covered by the perft test suite.
#include "magic.hpp"

#include <cstdint>

#include "bitboard.hpp"

namespace idk {
namespace {

constexpr int kMaxBishopBits = 9;   // 2^9 = 512 entries
constexpr int kMaxRookBits = 12;    // 2^12 = 4096 entries

Bitboard bishopMasks[64];
Bitboard rookMasks[64];
Bitboard bishopMagics[64];
Bitboard rookMagics[64];
Bitboard bishopTable[64][1 << kMaxBishopBits];
Bitboard rookTable[64][1 << kMaxRookBits];

Bitboard knightTable[64];
Bitboard kingTable[64];
Bitboard pawnTable[2][64];

bool onBoard(int file, int rank) { return file >= 0 && file < 8 && rank >= 0 && rank < 8; }

// Directions: N, S, E, W, NE, NW, SE, SW as (dfile, drank).
constexpr int kRookDirs[4][2] = {{0, 1}, {0, -1}, {1, 0}, {-1, 0}};
constexpr int kBishopDirs[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};

// Precomputed magic numbers, squares a1..h8.
constexpr Bitboard kBishopMagics[64] = {
    0x0002240820840982ULL, 0x0068010802114090ULL, 0x00c10400808004a0ULL, 0x0024040084201081ULL,
    0x8821104000084000ULL, 0x0c44440240084040ULL, 0x4104020804064000ULL, 0x0002220104114001ULL,
    0x0001102268081891ULL, 0xc0801022008c0080ULL, 0x2100100408802002ULL, 0x00001c0400840000ULL,
    0x300141104000b240ULL, 0x4020120111480040ULL, 0x403009008220201bULL, 0x9020008401011008ULL,
    0xc004866014040844ULL, 0x0010000910011440ULL, 0x2004004208181100ULL, 0x0208201444010000ULL,
    0x4002001422010000ULL, 0xa00a014020842000ULL, 0x0002810504982008ULL, 0x2841002201108200ULL,
    0x3008c85005200800ULL, 0x8811200010040500ULL, 0x20080200e4222200ULL, 0x00080800120a0048ULL,
    0x0000840218802000ULL, 0x0021020039080100ULL, 0x0401005484044402ULL, 0x04040080014c4400ULL,
    0x8010288444201404ULL, 0x020e028220200840ULL, 0x0484002400220408ULL, 0x0000020080280080ULL,
    0x4040004100101100ULL, 0x0180810d006a1000ULL, 0x9001810404020228ULL, 0xc418008100222100ULL,
    0x10008808c0880810ULL, 0x8001040202202105ULL, 0x0011004802001040ULL, 0x0402022018000108ULL,
    0x2060100200810811ULL, 0x0001020081020200ULL, 0x6102900404800500ULL, 0x0902208401081080ULL,
    0x1004441220100080ULL, 0x8400208c04200000ULL, 0x0008024402210026ULL, 0x0028200084110422ULL,
    0x0000024008a60106ULL, 0x420020820a1a0208ULL, 0x0810200141420019ULL, 0x0010300a00524814ULL,
    0x0800854108a02010ULL, 0x0684108401380200ULL, 0x4800480446009010ULL, 0x3001000101048800ULL,
    0x020a054490821200ULL, 0x80000005a0340100ULL, 0x0008041010020881ULL, 0x8020025408142440ULL,
};
constexpr Bitboard kRookMagics[64] = {
    0x1180008240002015ULL, 0xc200110200204081ULL, 0x8480200082100008ULL, 0x0200120008204004ULL,
    0x1001008008204010ULL, 0x5200040802001001ULL, 0x2080008001000200ULL, 0x8200011444208204ULL,
    0x0450800040008022ULL, 0x4010804000802000ULL, 0x0000802000801000ULL, 0x3080808008001000ULL,
    0x00a0808008000400ULL, 0xa220808004000200ULL, 0x4818808200800100ULL, 0x0020801268800300ULL,
    0x0108248000400080ULL, 0x8090004040002000ULL, 0x4020008020100081ULL, 0x0090008008001080ULL,
    0x0080808008000402ULL, 0x0002008080040002ULL, 0x0000040001080210ULL, 0x22040a0018804104ULL,
    0x204000208000408cULL, 0x0500500040002000ULL, 0x0080104100200100ULL, 0x0010040040400800ULL,
    0x1000040080080080ULL, 0x8700040080800200ULL, 0x0003010080800200ULL, 0x0081040200004081ULL,
    0x0000400080800020ULL, 0x0080402001401000ULL, 0x48a0080040401004ULL, 0x3000080080801004ULL,
    0x2448080080800400ULL, 0x2008800400800200ULL, 0x0000800200800100ULL, 0x0401294406000381ULL,
    0x4080002000414004ULL, 0x0480400100830028ULL, 0x0008804200120020ULL, 0x0000100008008080ULL,
    0x1044080005010010ULL, 0x0202000410020008ULL, 0x0950040200010100ULL, 0x0040008400420021ULL,
    0x0040820041002200ULL, 0x0200802000400080ULL, 0x2320100080200080ULL, 0x0c10100008008080ULL,
    0x0008020040040040ULL, 0x0008044020100801ULL, 0x0203000200040100ULL, 0x00400c2040890200ULL,
    0x0480008048201101ULL, 0x1400208042010012ULL, 0x02010020000c1041ULL, 0x0804080410002101ULL,
    0x1402001008042002ULL, 0x0005000208040001ULL, 0xc00420b138100204ULL, 0x4000002084004102ULL,
};

// Squares that can block rays from `sq`. The last square of each ray (the
// board edge) is excluded: its occupancy never affects the attack set.
// All other squares on the ray — including edge squares that are not the
// ray endpoint, e.g. b1 for a rook on a1 — must be in the mask.
Bitboard slidingMask(Square sq, const int (&dirs)[4][2]) {
    Bitboard mask = 0;
    const int f0 = fileOf(sq), r0 = rankOf(sq);
    for (const auto& d : dirs) {
        int f = f0, r = r0;
        while (true) {
            f += d[0];
            r += d[1];
            if (!onBoard(f, r)) break;
            const bool isLast = !onBoard(f + d[0], r + d[1]);
            if (!isLast) mask |= bit(makeSquare(f, r));
        }
    }
    return mask;
}

// True attacks from `sq` with the given blockers (subset of the mask).
Bitboard slidingAttacks(Square sq, Bitboard blockers, const int (&dirs)[4][2]) {
    Bitboard att = 0;
    const int f0 = fileOf(sq), r0 = rankOf(sq);
    for (const auto& d : dirs) {
        int f = f0, r = r0;
        while (true) {
            f += d[0];
            r += d[1];
            if (!onBoard(f, r)) break;
            const Square s = makeSquare(f, r);
            att |= bit(s);
            if (blockers & bit(s)) break;
        }
    }
    return att;
}

// Fill one attack table from its magic number.
void fillTable(Square sq, Bitboard mask, Bitboard magic, Bitboard* table,
               const int (&dirs)[4][2]) {
    const int shift = 64 - popcount(mask);
    Bitboard sub = 0;
    do {
        table[(sub * magic) >> shift] = slidingAttacks(sq, sub, dirs);
        sub = (sub - mask) & mask;
    } while (sub != 0);
}

}  // namespace

void initAttackTables() {
    // Knights
    constexpr int kKnightJumps[8][2] = {{1, 2}, {2, 1}, {2, -1}, {1, -2},
                                        {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};
    for (Square sq = 0; sq < 64; ++sq) {
        Bitboard bb = 0;
        const int f0 = fileOf(sq), r0 = rankOf(sq);
        for (const auto& j : kKnightJumps) {
            const int f = f0 + j[0], r = r0 + j[1];
            if (onBoard(f, r)) bb |= bit(makeSquare(f, r));
        }
        knightTable[sq] = bb;
    }
    // King
    for (Square sq = 0; sq < 64; ++sq) {
        Bitboard bb = 0;
        const int f0 = fileOf(sq), r0 = rankOf(sq);
        for (int df = -1; df <= 1; ++df) {
            for (int dr = -1; dr <= 1; ++dr) {
                if (df == 0 && dr == 0) continue;
                const int f = f0 + df, r = r0 + dr;
                if (onBoard(f, r)) bb |= bit(makeSquare(f, r));
            }
        }
        kingTable[sq] = bb;
    }
    // Pawns
    for (Square sq = 0; sq < 64; ++sq) {
        const int f0 = fileOf(sq), r0 = rankOf(sq);
        Bitboard w = 0, b = 0;
        if (onBoard(f0 - 1, r0 + 1)) w |= bit(makeSquare(f0 - 1, r0 + 1));
        if (onBoard(f0 + 1, r0 + 1)) w |= bit(makeSquare(f0 + 1, r0 + 1));
        if (onBoard(f0 - 1, r0 - 1)) b |= bit(makeSquare(f0 - 1, r0 - 1));
        if (onBoard(f0 + 1, r0 - 1)) b |= bit(makeSquare(f0 + 1, r0 - 1));
        pawnTable[WHITE][sq] = w;
        pawnTable[BLACK][sq] = b;
    }
}

void initMagic() {
    for (Square sq = 0; sq < 64; ++sq) {
        bishopMasks[sq] = slidingMask(sq, kBishopDirs);
        rookMasks[sq] = slidingMask(sq, kRookDirs);
        bishopMagics[sq] = kBishopMagics[sq];
        rookMagics[sq] = kRookMagics[sq];
    }
    for (Square sq = 0; sq < 64; ++sq) {
        fillTable(sq, bishopMasks[sq], bishopMagics[sq], bishopTable[sq], kBishopDirs);
        fillTable(sq, rookMasks[sq], rookMagics[sq], rookTable[sq], kRookDirs);
    }
}

Bitboard bishopAttacks(Square sq, Bitboard occupancy) {
    const Bitboard occ = occupancy & bishopMasks[sq];
    const int idx = static_cast<int>((occ * bishopMagics[sq]) >> (64 - popcount(bishopMasks[sq])));
    return bishopTable[sq][idx];
}

Bitboard rookAttacks(Square sq, Bitboard occupancy) {
    const Bitboard occ = occupancy & rookMasks[sq];
    const int idx = static_cast<int>((occ * rookMagics[sq]) >> (64 - popcount(rookMasks[sq])));
    return rookTable[sq][idx];
}

Bitboard knightAttacks(Square sq) { return knightTable[sq]; }
Bitboard kingAttacks(Square sq) { return kingTable[sq]; }
Bitboard pawnAttacks(Square sq, int color) { return pawnTable[color][sq]; }

}  // namespace idk
