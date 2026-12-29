// search.hpp — Negamax search with alpha-beta pruning, iterative
// deepening, quiescence search, transposition table and move ordering
// (MVV-LVA, killer moves, history heuristic).
#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "board.hpp"

namespace idk {

struct SearchLimits {
    int maxDepth = 64;
    int64_t softTimeMs = -1;  // stop starting new iterations after this
    int64_t hardTimeMs = -1;  // abort the current iteration after this
    uint64_t maxNodes = 0;    // 0 = unlimited
    bool infinite = false;
    std::vector<Move> rootFilter;  // if non-empty, only these root moves are searched
};

struct SearchResult {
    Move bestMove;
    int score = 0;
    int depth = 0;
    int selDepth = 0;
    uint64_t nodes = 0;
    int64_t timeMs = 0;
    std::vector<Move> pv;
};

enum TTFlag : uint8_t { TT_EMPTY = 0, TT_EXACT = 1, TT_LOWER = 2, TT_UPPER = 3 };

struct TTEntry {
    uint64_t key = 0;
    int32_t score = 0;
    int32_t depth = -1;
    uint8_t flag = TT_EMPTY;
    uint8_t age = 0;
    Move bestMove;
};

class TranspositionTable {
   public:
    void resize(size_t megabytes);
    void clear();
    void newSearch();
    TTEntry* probe(uint64_t key);
    void store(uint64_t key, int depth, int score, uint8_t flag, Move bestMove, int ply);

   private:
    std::vector<TTEntry> table_;
    size_t mask_ = 0;
    int age_ = 0;
};

class Searcher {
   public:
    Board board;  // private copy, safe to search on a background thread
    TranspositionTable tt;

    void clear();
    // Reset the per-search state (stop flag, killers, history, PV counters)
    // while keeping the transposition table. UCI calls this before every
    // `go`, so hash entries carry over from one move to the next; clear()
    // stays for ucinewgame and "Clear Hash".
    void prepareSearch();
    void setHashSize(size_t megabytes) { tt.resize(megabytes); }

    // Runs iterative deepening. Prints "info ..." lines to stdout.
    SearchResult search(const SearchLimits& limits);
    // Background variant: prepareSearch() has already cleared the stop flag,
    // so an immediate UCI stop cannot be overwritten when the thread starts.
    SearchResult searchBackground(const SearchLimits& limits);
    void requestStop() { stopFlag_.store(true); }

   private:
    std::atomic<bool> stopFlag_{false};
    uint64_t nodes_ = 0;
    int selDepth_ = 0;
    Move killers_[MAX_PLY][2]{};
    int history_[2][64][64]{};
    Move pvTable_[MAX_PLY][MAX_PLY]{};
    int pvLength_[MAX_PLY]{};
    SearchLimits limits_;
    std::chrono::steady_clock::time_point startTime_;

    SearchResult searchImpl(const SearchLimits& limits, bool resetStop);
    bool shouldStop();
    int negamax(int depth, int alpha, int beta, int ply);
    int quiescence(int alpha, int beta, int ply);
    void orderMoves(Move* moves, int n, Move ttMove, int ply);
    int evaluateSideToMove();
    // Late-move reduction for `moveCount`-th move at `depth` (always >= 1 and
    // never deeper than depth - 2, so the reduced depth stays >= 1).
    int lmrReduction(int depth, int moveCount) const;
    // True when the previous ply was a null move, which stops null moves
    // from chaining.
    bool lastMoveWasNull() const;
    // Halve the history counters between iterations: keeps them inside int
    // range on long searches and lets recent results dominate.
    void ageHistory();
};

}  // namespace idk
