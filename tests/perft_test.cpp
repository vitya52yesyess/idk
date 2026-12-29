// perft_test.cpp — unit tests: perft reference values, FEN round-trip,
// special rules (castling, en passant), checkmate/stalemate, draws,
// Zobrist consistency and a mate-in-1 search test.
#include <algorithm>
#include <cctype>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "board.hpp"
#include "eval.hpp"
#include "magic.hpp"
#include "perft.hpp"
#include "search.hpp"

using namespace idk;

namespace {

int failures = 0;

void check(bool cond, const std::string& msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << std::endl;
        ++failures;
    }
}

void checkPerft(const std::string& fen, int depth, uint64_t expected) {
    Board b;
    if (!b.setFEN(fen)) {
        check(false, "setFEN failed: " + fen);
        return;
    }
    const uint64_t nodes = perft(b, depth);
    if (nodes != expected) {
        std::cerr << "FAIL: perft(" << depth << ") for " << fen << ": got " << nodes
                  << ", expected " << expected << std::endl;
        ++failures;
    } else {
        std::cout << "ok: perft(" << depth << ") = " << nodes << "  [" << fen << "]" << std::endl;
    }
}

void checkFenRoundTrip(const std::string& fen) {
    Board b;
    check(b.setFEN(fen), "setFEN: " + fen);
    check(b.toFEN() == fen, "FEN round-trip: " + fen + " -> " + b.toFEN());
}

bool hasLegalMove(Board& b, const std::string& uci) {
    Move m;
    return b.parseMove(uci, m);
}

// Independent mate oracle: brute-force minimax built only on the trusted
// primitives generateLegalMoves / makeMove / unmakeMove / inCheck. It has no
// transposition table, no pruning and no heuristics, so it is a valid
// reference for checking that null-move pruning and late move reductions do
// not hide a forced mate. Returns the number of moves to mate for the side to
// move, or -1 when there is no forced mate within `moves`.
int mateInMoves(Board& b, int moves) {
    int best = -1;
    Move candidates[MAX_MOVES];
    const int n = b.generateLegalMoves(candidates);
    for (int i = 0; i < n; ++i) {
        b.makeMove(candidates[i]);
        int distance = -1;
        Move replies[MAX_MOVES];
        const int rn = b.generateLegalMoves(replies);
        if (rn == 0) {
            if (b.inCheck(b.side)) distance = 1;  // checkmate
        } else if (moves > 1) {
            // The mate must be forced against every reply; the longest reply
            // sets the distance.
            int longest = 0;
            bool forced = true;
            for (int j = 0; j < rn; ++j) {
                b.makeMove(replies[j]);
                const int sub = mateInMoves(b, moves - 1);
                b.unmakeMove();
                if (sub < 0) {
                    forced = false;
                    break;
                }
                if (sub > longest) longest = sub;
            }
            if (forced) distance = 1 + longest;
        }
        b.unmakeMove();
        // Keep the shortest mate: returning the first one found would report
        // a longer distance when an earlier move in the list also mates.
        if (distance > 0 && (best < 0 || distance < best)) best = distance;
    }
    return best;
}

// Vertically mirror a FEN and swap the colours: ranks are reversed, piece
// letters change case, the side to move and the castling rights swap, and the
// en passant square flips rank. A mirrored position must evaluate to exactly
// the opposite score, which is a strong check on every colour-dependent term
// (piece-square tables, pawn structure, mobility).
std::string mirrorFen(const std::string& fen) {
    std::istringstream in(fen);
    std::string placement, side, castling, ep, halfmove, fullmove;
    in >> placement >> side >> castling >> ep >> halfmove >> fullmove;

    std::vector<std::string> ranks;
    std::string current;
    for (char c : placement) {
        if (c == '/') {
            ranks.push_back(current);
            current.clear();
        } else {
            current += c;
        }
    }
    ranks.push_back(current);

    std::string mirrored;
    for (size_t i = ranks.size(); i-- > 0;) {
        for (char c : ranks[i])
            mirrored += std::isupper(static_cast<unsigned char>(c))
                            ? std::tolower(static_cast<unsigned char>(c))
                            : std::toupper(static_cast<unsigned char>(c));
        if (i > 0) mirrored += '/';
    }

    std::string swappedCastling;
    for (char c : castling) {
        switch (c) {
            case 'K': swappedCastling += 'k'; break;
            case 'Q': swappedCastling += 'q'; break;
            case 'k': swappedCastling += 'K'; break;
            case 'q': swappedCastling += 'Q'; break;
            default: swappedCastling += c; break;
        }
    }
    // Keep the canonical KQkq order so the result is a well-formed FEN.
    const std::string order = "KQkq";
    std::string sortedCastling;
    for (char want : order)
        if (swappedCastling.find(want) != std::string::npos) sortedCastling += want;
    if (sortedCastling.empty()) sortedCastling = "-";

    std::string mirroredEp = "-";
    if (ep != "-" && ep.size() == 2)
        mirroredEp = std::string(1, ep[0]) + static_cast<char>('1' + (7 - (ep[1] - '1')));

    return mirrored + (side == "w" ? " b " : " w ") + sortedCastling + " " + mirroredEp + " " +
           halfmove + " " + fullmove;
}

}  // namespace

int main() {
    initAttackTables();
    initMagic();
    initZobrist();

    const std::string kStart = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    const std::string kKiwipete =
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1";
    const std::string kPos3 = "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1";
    const std::string kPos4 = "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1";
    const std::string kPos5 = "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8";
    const std::string kPos6 =
        "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10";

    // ---- Perft reference values (chessprogramming wiki) ----
    checkPerft(kStart, 1, 20);
    checkPerft(kStart, 2, 400);
    checkPerft(kStart, 3, 8902);
    checkPerft(kStart, 4, 197281);
    checkPerft(kStart, 5, 4865609);

    checkPerft(kKiwipete, 1, 48);
    checkPerft(kKiwipete, 2, 2039);
    checkPerft(kKiwipete, 3, 97862);
    checkPerft(kKiwipete, 4, 4085603);

    checkPerft(kPos3, 1, 14);
    checkPerft(kPos3, 2, 191);
    checkPerft(kPos3, 3, 2812);
    checkPerft(kPos3, 4, 43238);
    checkPerft(kPos3, 5, 674624);

    checkPerft(kPos4, 1, 6);
    checkPerft(kPos4, 2, 264);
    checkPerft(kPos4, 3, 9467);
    checkPerft(kPos4, 4, 422333);

    checkPerft(kPos5, 1, 44);
    checkPerft(kPos5, 2, 1486);
    checkPerft(kPos5, 3, 62379);

    checkPerft(kPos6, 1, 46);
    checkPerft(kPos6, 2, 2079);
    checkPerft(kPos6, 3, 89890);

    // After 1.e4 (exercises the en passant target square).
    checkPerft("rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1", 1, 20);
    checkPerft("rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1", 2, 600);
    checkPerft("rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1", 3, 13160);

    // ---- FEN round-trip ----
    checkFenRoundTrip(kStart);
    checkFenRoundTrip(kKiwipete);
    checkFenRoundTrip(kPos3);
    checkFenRoundTrip(kPos4);
    checkFenRoundTrip(kPos5);
    checkFenRoundTrip(kPos6);
    {
        Board b;
        b.setStartPos();
        const std::string before = b.toFEN();
        check(!b.setFEN("not a valid FEN"), "invalid FEN is rejected");
        check(b.toFEN() == before, "invalid FEN leaves the board unchanged");
    }

    // ---- En passant ----
    {
        Board b;
        check(b.setFEN("8/8/8/3Pp3/8/8/8/4K2k w - e6 0 1"), "ep FEN");
        check(hasLegalMove(b, "d5e6"), "legal en passant capture d5e6");
        Move m;
        check(b.parseMove("d5e6", m), "parse d5e6");
        b.makeMove(m);
        check(b.toFEN() == "8/8/4P3/8/8/8/8/4K2k b - - 0 1",
              "en passant removes the captured pawn: " + b.toFEN());
        b.unmakeMove();
        check(b.toFEN() == "8/8/8/3Pp3/8/8/8/4K2k w - e6 0 1", "unmake restores ep position");
    }
    {
        // En passant capture that would expose the king is illegal.
        Board b;
        check(b.setFEN("8/8/8/8/k2Pp2Q/8/8/4K3 b - d3 0 1"), "ep pin FEN");
        check(!hasLegalMove(b, "e4d3"), "en passant pin: e4d3 must be illegal");
        check(!b.hasLegalEnPassantCapture(), "pinned en passant is not legal");
    }
    {
        // A target square without the pawn that just double-pushed cannot
        // produce a phantom en passant capture.
        Board b;
        check(b.setFEN("4k3/8/8/4P3/8/8/8/4K3 w - d6 0 1"), "missing ep pawn FEN");
        check(!hasLegalMove(b, "e5d6"), "en passant requires the captured pawn");
    }
    {
        // An en passant target with no legal capture must not affect the
        // position key used for repetition detection.
        Board withEp, withoutEp;
        check(withEp.setFEN("4k3/8/8/8/4P3/8/8/4K3 b - e3 0 1"), "irrelevant ep FEN");
        check(withoutEp.setFEN("4k3/8/8/8/4P3/8/8/4K3 b - - 0 1"), "no ep FEN");
        check(withEp.key == withoutEp.key, "irrelevant en passant target is absent from key");

        check(withEp.setFEN("4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1"), "legal ep key FEN");
        check(withoutEp.setFEN("4k3/8/8/3pP3/8/8/8/4K3 w - - 0 1"), "legal ep comparison FEN");
        check(withEp.hasLegalEnPassantCapture(), "legal en passant capture detected");
        check(withEp.key != withoutEp.key, "legal en passant target affects key");
    }

    // ---- Castling ----
    {
        Board b;
        check(b.setFEN("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1"), "castle FEN");
        check(hasLegalMove(b, "e1g1"), "white O-O legal");
        check(hasLegalMove(b, "e1c1"), "white O-O-O legal");
    }
    {
        // Black rook on f2 attacks f1: O-O is illegal, O-O-O is fine.
        Board b;
        check(b.setFEN("r3k2r/8/8/8/8/8/5r2/R3K2R w KQkq - 0 1"), "castle through check FEN");
        check(!hasLegalMove(b, "e1g1"), "castling through check must be illegal");
        check(hasLegalMove(b, "e1c1"), "queenside castling still legal");
    }
    {
        // Castling rights are lost when the rook is captured.
        Board b;
        check(b.setFEN("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1"), "castle rights FEN");
        Move m;
        check(b.parseMove("a1a8", m), "parse a1a8");
        b.makeMove(m);
        check(b.toFEN() == "R3k2r/8/8/8/8/8/8/4K2R b Kk - 0 1",
              "rook capture clears castling rights: " + b.toFEN());
    }
    {
        // A castling right without the corresponding rook is not enough.
        Board b;
        check(b.setFEN("4k3/8/8/8/8/8/8/4K3 w KQ - 0 1"), "missing rooks FEN");
        check(!hasLegalMove(b, "e1g1"), "castling requires a rook on h1");
        check(!hasLegalMove(b, "e1c1"), "castling requires a rook on a1");
    }

    // ---- Checkmate / stalemate ----
    {
        Board b;  // Fool's mate final position: White is mated.
        check(b.setFEN("rnb1kbnr/pppp1ppp/8/4p3/6Pq/5P2/PPPPP2P/RNBQKBNR w KQkq - 1 3"),
              "mate FEN");
        Move moves[MAX_MOVES];
        check(b.generateLegalMoves(moves) == 0, "checkmate: no legal moves");
        check(b.inCheck(WHITE), "checkmate: white is in check");
    }
    {
        Board b;  // Stalemate: Black to move, no legal moves, not in check.
        check(b.setFEN("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1"), "stalemate FEN");
        Move moves[MAX_MOVES];
        check(b.generateLegalMoves(moves) == 0, "stalemate: no legal moves");
        check(!b.inCheck(BLACK), "stalemate: black is not in check");
    }

    // ---- Draws ----
    {
        Board b;
        check(b.setFEN("8/8/8/8/8/8/8/K1k5 w - - 0 1"), "K vs K FEN");
        check(b.isDraw(), "K vs K is a draw");
        check(b.setFEN("8/8/8/8/8/8/8/K1k1B3 w - - 0 1"), "K+B vs K FEN");
        check(b.isDraw(), "K+B vs K is a draw");
        check(b.setFEN("8/8/8/8/8/8/8/K1k5 w - - 100 60"), "50-move FEN");
        check(b.isDraw(), "halfmove clock 100 is a draw");
    }
    {
        // Threefold repetition via knight shuffles.
        Board b;
        b.setStartPos();
        const char* seq[] = {"g1f3", "g8f6", "f3g1", "f6g8", "g1f3", "g8f6", "f3g1", "f6g8"};
        for (int i = 0; i < 8; ++i) {
            Move m;
            check(b.parseMove(seq[i], m), std::string("repetition move ") + seq[i]);
            b.makeMove(m);
            if (i == 3) check(b.repetitionCount() == 2, "twofold repetition is not threefold");
        }
        check(b.repetitionCount() >= 3, "threefold repetition detected");
        check(b.isDraw(), "threefold repetition is a draw");
    }

    // ---- Zobrist consistency: incremental key == computed key ----
    {
        Board b;
        b.setStartPos();
        const char* seq[] = {"e2e4", "e7e5", "g1f3", "b8c6", "f1c4", "g8f6", "e1g1", "f8c5"};
        const std::string startFen = b.toFEN();
        for (const char* uci : seq) {
            Move m;
            check(b.parseMove(uci, m), std::string("zobrist move ") + uci);
            b.makeMove(m);
            check(b.key == b.computeKey(), std::string("zobrist key after ") + uci);
        }
        for (int i = 0; i < 8; ++i) b.unmakeMove();
        check(b.toFEN() == startFen, "unmake x8 restores the start position");
        check(b.key == b.computeKey(), "zobrist key restored after unmakes");
    }
    {
        // Exercise incremental hashing through a double push, a legal en
        // passant capture, and complete unmake restoration.
        Board b;
        b.setStartPos();
        const std::string startFen = b.toFEN();
        const uint64_t startKey = b.key;
        const char* seq[] = {"e2e4", "a7a6", "e4e5", "d7d5", "e5d6"};
        for (const char* uci : seq) {
            Move m;
            check(b.parseMove(uci, m), std::string("ep zobrist move ") + uci);
            b.makeMove(m);
            check(b.key == b.computeKey(), std::string("ep zobrist key after ") + uci);
        }
        for (int i = 0; i < 5; ++i) b.unmakeMove();
        check(b.toFEN() == startFen, "ep unmake restores FEN");
        check(b.key == startKey && b.key == b.computeKey(), "ep unmake restores key");
    }

    // ---- Search: mate in 1 ----
    {
        Board b;
        check(b.setFEN("6k1/5ppp/8/8/8/8/8/R6K w - - 0 1"), "mate-in-1 FEN");
        Searcher s;
        s.board = b;
        s.setHashSize(16);
        SearchLimits limits;
        limits.maxDepth = 3;
        const SearchResult r = s.search(limits);
        check(r.bestMove.toString() == "a1a8", "mate in 1: bestmove a1a8, got " + r.bestMove.toString());
        check(r.score > MATE_SCORE - 1000, "mate in 1: score is a mate score");
    }
    {
        // Search from the start position returns a legal move.
        Board b;
        b.setStartPos();
        Searcher s;
        s.board = b;
        s.setHashSize(16);
        SearchLimits limits;
        limits.maxDepth = 3;
        const SearchResult r = s.search(limits);
        check(!r.bestMove.isNull(), "startpos search returns a move");
        check(hasLegalMove(b, r.bestMove.toString()), "startpos bestmove is legal");
    }
    {
        // Qc7 stalemates Black. Restrict the root to that move so the test
        // specifically exercises stalemate detection at a qsearch leaf.
        Board b;
        check(b.setFEN("2Q5/kB6/8/8/8/1K6/8/8 w - - 0 1"), "qsearch stalemate FEN");
        Move stalemateMove;
        check(b.parseMove("c8c7", stalemateMove), "parse stalemate move");
        Searcher s;
        s.board = b;
        s.setHashSize(16);
        SearchLimits limits;
        limits.maxDepth = 1;
        limits.rootFilter.push_back(stalemateMove);
        const SearchResult r = s.search(limits);
        check(r.bestMove.toString() == "c8c7", "qsearch stalemate: bestmove");
        check(r.score == 0, "qsearch stalemate: score is draw, got " + std::to_string(r.score));
    }

    // ---- Null move (null-move pruning support) ----
    {
        Board b;
        check(b.setFEN("r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 4 4"),
              "null move FEN");
        const std::string before = b.toFEN();
        const uint64_t beforeKey = b.key;
        const Bitboard piecesBefore = b.all;
        const int halfmoveBefore = b.halfmove;
        const int castlingBefore = b.castling;
        const size_t historyBefore = b.history.size();

        b.makeNullMove();
        check(b.side == BLACK, "null move flips the side to move");
        check(b.all == piecesBefore, "null move leaves every piece in place");
        check(b.castling == castlingBefore, "null move keeps the castling rights");
        check(b.halfmove == halfmoveBefore,
              "null move must not advance the halfmove clock (50-move rule)");
        check(b.ep == -1, "null move clears the en passant target");
        check(b.key != beforeKey, "null move changes the key");
        check(b.key == b.computeKey(), "null move key equals the recomputed key");
        check(b.history.size() == historyBefore + 1, "null move pushes one undo record");
        check(b.history.back().move.isNull(), "null move is recorded as a null Move");
        b.unmakeNullMove();
        check(b.toFEN() == before, "unmakeNullMove restores the FEN: " + b.toFEN());
        check(b.key == beforeKey && b.key == b.computeKey(), "unmakeNullMove restores the key");
        check(b.history.size() == historyBefore, "unmakeNullMove pops the undo record");
    }
    {
        // A legal en passant target must vanish from the key across a null
        // move and come back afterwards.
        Board b;
        check(b.setFEN("4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1"), "null move en passant FEN");
        const std::string before = b.toFEN();
        const uint64_t beforeKey = b.key;
        check(b.hasLegalEnPassantCapture(), "en passant is legal before the null move");
        b.makeNullMove();
        check(!b.hasLegalEnPassantCapture(), "no en passant target during a null move");
        check(b.key == b.computeKey(), "key stays canonical during a null move");
        b.unmakeNullMove();
        check(b.toFEN() == before && b.key == beforeKey, "en passant restored by unmakeNullMove");
        check(b.hasLegalEnPassantCapture(), "en passant is legal again after unmakeNullMove");
    }
    {
        // A real move on top of a null move must clear the null marker, so
        // null moves can never chain in the search.
        Board b;
        b.setStartPos();
        b.makeNullMove();
        check(b.history.back().move.isNull(), "null marker set by makeNullMove");
        Move m;
        check(b.parseMove("e7e5", m), "parse e7e5 after a null move");
        b.makeMove(m);
        check(!b.history.back().move.isNull(), "a real move clears the null marker");
        b.unmakeMove();
        b.unmakeNullMove();
        check(b.toFEN() == kStart && b.key == b.computeKey(),
              "start position restored after null move + move + unmakes: " + b.toFEN());
    }
    {
        // Zugzwang guard used by null-move pruning.
        Board b;
        check(b.setFEN("8/8/8/4k3/8/8/8/4K3 w - - 0 1"), "kings only FEN");
        check(b.nonPawnMaterial(WHITE) == 0, "kings only: no non-pawn material");
        check(b.setFEN("8/8/8/4k3/8/8/8/3PK3 w - - 0 1"), "king and pawn FEN");
        check(b.nonPawnMaterial(WHITE) == 0, "king and pawn only: no non-pawn material");
        check(b.setFEN("8/8/8/4k3/8/8/8/3NK3 w - - 0 1"), "king and knight FEN");
        check(b.nonPawnMaterial(WHITE) != 0, "a knight counts as non-pawn material");
        check(b.setFEN("8/8/8/4k3/8/8/8/R3K3 w - - 0 1"), "king and rook FEN");
        check(b.nonPawnMaterial(BLACK) == 0, "the guard is per colour");
    }

    // ---- Evaluation: colour symmetry ----
    {
        const char* positions[] = {
            kStart.c_str(),
            kKiwipete.c_str(),
            kPos3.c_str(),
            kPos4.c_str(),
            kPos5.c_str(),
            kPos6.c_str(),
            "4k3/pp6/8/4P3/8/8/PP6/4K3 w - - 0 1",
            "8/8/8/3k4/8/3K4/3P4/8 w - - 0 1",
            "4k3/1ppp4/8/8/8/1P6/1PP5/4K3 w - - 0 1",
            "r1b1k1nr/pppp1ppp/2n5/2b1p3/2B1P3/5Q2/PPPP1PPP/RNB1K1NR w KQkq - 0 1",
            "8/2p4p/8/1P6/8/8/8/k1P4K b - - 0 1",
        };
        for (const char* fen : positions) {
            Board white, mirrored;
            check(white.setFEN(fen), std::string("symmetry: setFEN ") + fen);
            const std::string mirror = mirrorFen(fen);
            check(mirrored.setFEN(mirror),
                  std::string("symmetry: mirrored setFEN ") + mirror + " (from " + fen + ")");
            const int a = evaluate(white);
            const int b = evaluate(mirrored);
            check(a == -b, std::string("evaluation is colour-symmetric for ") + fen + ": " +
                               std::to_string(a) + " vs " + std::to_string(b) + " (mirror " +
                               mirror + ")");
        }
        Board start;
        start.setStartPos();
        check(evaluate(start) == 0, "the start position evaluates to exactly 0");
    }

    // ---- Evaluation: pawn structure and mobility ----
    {
        // Passed pawn. Both sides have two pawns, every black pawn sits on
        // the 7th rank where the pawn tables are file-independent, and the
        // isolated/doubled counts match, so the only difference is that
        // White's e5 pawn is passed in the first position and blocked by e7
        // in the second.
        Board passed, blocked;
        check(passed.setFEN("4k3/p6p/8/4P3/8/8/6P1/4K3 w - - 0 1"), "passed pawn FEN");
        check(blocked.setFEN("4k3/4p2p/8/4P3/8/8/6P1/4K3 w - - 0 1"), "blocked pawn FEN");
        check(evaluate(passed) > evaluate(blocked),
              "an unblocked passed pawn scores higher than a blocked one: " +
                  std::to_string(evaluate(passed)) + " vs " + std::to_string(evaluate(blocked)));

        // A passed pawn further advanced is worth more.
        Board low, high;
        check(low.setFEN("4k3/p6p/8/8/8/4P1P1/8/4K3 w - - 0 1"), "passed pawn on e3 FEN");
        check(high.setFEN("4k3/p6p/8/4P1P1/8/8/8/4K3 w - - 0 1"), "passed pawn on e5 FEN");
        check(evaluate(high) > evaluate(low),
              "a more advanced passed pawn scores higher: " + std::to_string(evaluate(high)) +
                  " vs " + std::to_string(evaluate(low)));

        // Doubled pawns. Both positions have three pawns per side, no passed
        // pawns and no isolated pawns; the first one has two pawns on b.
        Board doubled, healthy;
        check(doubled.setFEN("4k3/1ppp4/8/8/8/1P6/1PP5/4K3 w - - 0 1"), "doubled FEN");
        check(healthy.setFEN("4k3/1ppp4/8/8/8/8/1PPP4/4K3 w - - 0 1"), "no doubled FEN");
        check(evaluate(doubled) < evaluate(healthy),
              "doubled pawns are penalised: " + std::to_string(evaluate(doubled)) + " vs " +
                  std::to_string(evaluate(healthy)));

        // Isolated pawns. Only the white pawn structure differs: a2 and d2
        // have no neighbouring white pawns, b2 and c2 support each other.
        // Black is identical in both, all four pawns sit on the 2nd/7th rank
        // where the pawn tables are file-independent, and nothing is passed,
        // so the difference is exactly the isolated penalty.
        Board isolated, supported;
        check(isolated.setFEN("4k3/1pp5/8/8/8/8/P2P4/4K3 w - - 0 1"), "isolated FEN");
        check(supported.setFEN("4k3/1pp5/8/8/8/8/1PP5/4K3 w - - 0 1"), "supported FEN");
        check(evaluate(isolated) < evaluate(supported),
              "isolated pawns are penalised: " + std::to_string(evaluate(isolated)) + " vs " +
                  std::to_string(evaluate(supported)));

        // Mobility: a knight in the centre has more squares than one in the
        // corner, with identical material.
        Board corner, centre;
        check(corner.setFEN("4k3/8/8/8/8/8/8/N3K3 w - - 0 1"), "knight on a1 FEN");
        check(centre.setFEN("4k3/8/8/8/3N4/8/8/4K3 w - - 0 1"), "knight on d4 FEN");
        check(evaluate(centre) > evaluate(corner),
              "a centralised knight scores higher: " + std::to_string(evaluate(centre)) + " vs " +
                  std::to_string(evaluate(corner)));

        // Mobility of a rook on an open file. The only difference is where
        // the two equal-value pawns stand: on a2/a7 they block the rook, on
        // h2/h7 they leave the a-file open. Both pawns are isolated in both
        // positions and nothing is passed, so this is purely mobility.
        Board blockedRook, openRook;
        check(blockedRook.setFEN("4k3/p7/8/8/8/8/P7/R3K3 w - - 0 1"), "rook behind own pawn");
        check(openRook.setFEN("4k3/7p/8/8/8/8/7P/R3K3 w - - 0 1"), "rook on an open file");
        check(evaluate(openRook) > evaluate(blockedRook),
              "a rook on an open file scores higher: " + std::to_string(evaluate(openRook)) +
                  " vs " + std::to_string(evaluate(blockedRook)));

        // Squares attacked by enemy pawns do not count as mobility. The
        // knight on f5 reaches d6, which the c7 pawn attacks; in the second
        // position the black pawns stand on a7/b7 (same rank, so the same
        // table values, and still supporting each other) and d6 stays free.
        // Everything else - passed, connected, doubled, isolated - matches.
        Board chased, free;
        check(chased.setFEN("4k3/2pp4/8/5N2/8/8/8/4K3 w - - 0 1"), "d6 attacked by c7 FEN");
        check(free.setFEN("4k3/pp6/8/5N2/8/8/8/4K3 w - - 0 1"), "d6 not attacked FEN");
        check(evaluate(free) > evaluate(chased),
              "mobility excludes squares attacked by enemy pawns: " +
                  std::to_string(evaluate(free)) + " vs " + std::to_string(evaluate(chased)));
    }

    // ---- Search with pruning must agree with the mate oracle ----
    {
        // For every position the pruned search has to report exactly the mate
        // distance the brute-force oracle finds, and it must not invent a mate
        // where there is none. The last column is the oracle's look-ahead.
        const struct {
            const char* fen;
            int lookAhead;
        } mates[] = {
            {"6k1/5ppp/8/8/8/8/5PPP/1R4K1 w - - 0 1", 1},                 // mate in 1
            {"6k1/5ppp/8/8/8/8/5PPP/rR4K1 w - - 0 1", 2},                 // rook pinned, no mate
            {"1k6/1p6/1P6/8/8/8/R7/K7 w - - 0 1", 2},                       // mate by zugzwang
            {"r2qkb1r/pp2nppp/3p4/2pNN1B1/2BnP3/3P4/PPP2PPP/R2b1RK1 w kq - 0 1", 2},
            {"7k/8/8/8/8/8/8/R5RK w - - 0 1", 2},                         // mate in 2
            {"6k1/4qppp/8/8/8/8/5PPP/R2Q2K1 w - - 0 1", 3},               // mate in 3
            {"5rk1/5ppp/8/8/8/8/5PPP/R2Q2K1 w - - 0 1", 3},               // defended, no mate
            {"4k3/pp6/8/4P3/8/8/PP6/4K3 w - - 0 1", 2},                   // passed pawn endgame
            {"8/8/8/3k4/8/3K4/3P4/8 w - - 0 1", 2},                      // no non-pawn material
        };
        for (const auto& testCase : mates) {
            Board b;
            check(b.setFEN(testCase.fen), std::string("mate test: setFEN ") + testCase.fen);
            const int oracle = mateInMoves(b, testCase.lookAhead);
            const int expectedScore =
                (oracle > 0) ? MATE_SCORE - (2 * oracle - 1) : 0;  // unused when oracle < 0

            Searcher s;
            s.board = b;
            s.setHashSize(16);
            SearchLimits limits;
            limits.maxDepth = (oracle > 0) ? 2 * oracle + 4 : 2 * testCase.lookAhead + 2;
            const SearchResult r = s.search(limits);

            if (oracle > 0) {
                check(r.score == expectedScore,
                      std::string("forced mate in ") + std::to_string(oracle) + " in " +
                          testCase.fen + ": score " + std::to_string(r.score) + ", expected " +
                          std::to_string(expectedScore));
            } else {
                check(r.score < MATE_SCORE - 1000,
                      std::string("no phantom mate in ") + testCase.fen + ": score " +
                          std::to_string(r.score));
            }
            check(!r.bestMove.isNull() && hasLegalMove(b, r.bestMove.toString()),
                  std::string("pruned search returns a legal move in ") + testCase.fen + ", got " +
                      r.bestMove.toString());
        }
    }
    {
        // A pawn-only endgame has no non-pawn material, so null-move pruning
        // must stand down (zugzwang). The search still has to return a legal
        // move and must not report a phantom mate.
        Board b;
        check(b.setFEN("8/8/8/3k4/8/3K4/3P4/8 w - - 0 1"), "pawn endgame FEN");
        Searcher s;
        s.board = b;
        s.setHashSize(16);
        SearchLimits limits;
        limits.maxDepth = 10;
        const SearchResult r = s.search(limits);
        check(!r.bestMove.isNull(), "pawn endgame search returns a move");
        check(hasLegalMove(b, r.bestMove.toString()),
              "pawn endgame bestmove is legal: " + r.bestMove.toString());
        check(r.score < MATE_SCORE - 1000, "pawn endgame reports no phantom mate");
    }
    {
        // The search must never return an illegal move, whatever the pruning
        // decides. Played out over a whole game from the start position.
        Board b;
        b.setStartPos();
        Searcher s;
        s.setHashSize(16);
        int plies = 0;
        for (int ply = 0; ply < 40; ++ply) {
            s.board = b;
            s.prepareSearch();
            SearchLimits limits;
            limits.maxDepth = 5;
            const SearchResult r = s.search(limits);
            if (r.bestMove.isNull()) break;  // mate or stalemate: the game is over
            Move m;
            check(b.parseMove(r.bestMove.toString(), m),
                  "search returned a legal move at ply " + std::to_string(ply) + ": " +
                      r.bestMove.toString());
            if (m.isNull()) break;
            b.makeMove(m);
            ++plies;
        }
        check(plies > 0, "the self-played search game produced at least one move");
    }

    if (failures == 0) {
        std::cout << "All tests passed." << std::endl;
        return 0;
    }
    std::cerr << failures << " test(s) failed." << std::endl;
    return 1;
}
