// perft_test.cpp — unit tests: perft reference values, FEN round-trip,
// special rules (castling, en passant), checkmate/stalemate, draws,
// Zobrist consistency and a mate-in-1 search test.
#include <iostream>
#include <string>

#include "board.hpp"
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

    if (failures == 0) {
        std::cout << "All tests passed." << std::endl;
        return 0;
    }
    std::cerr << failures << " test(s) failed." << std::endl;
    return 1;
}
