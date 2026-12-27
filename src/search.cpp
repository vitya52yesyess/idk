// search.cpp — see search.hpp.
#include "search.hpp"

#include <algorithm>
#include <chrono>
#include <sstream>

#include "eval.hpp"
#include "output.hpp"

namespace idk {

// ---------------------------------------------------------------------------
// Transposition table
// ---------------------------------------------------------------------------

void TranspositionTable::resize(size_t megabytes) {
    size_t entries = (megabytes * 1024 * 1024) / sizeof(TTEntry);
    // Round down to a power of two so indexing is a single AND.
    size_t pow2 = 1;
    while (pow2 * 2 <= entries) pow2 *= 2;
    table_.assign(pow2, TTEntry{});
    mask_ = pow2 - 1;
    age_ = 0;
}

void TranspositionTable::clear() {
    std::fill(table_.begin(), table_.end(), TTEntry{});
    age_ = 0;
}

void TranspositionTable::newSearch() {
    age_ = (age_ + 1) & 0xFF;
    if (age_ == 0) {
        // Do not let entries from 256 generations ago look current after
        // the 8-bit generation counter wraps.
        std::fill(table_.begin(), table_.end(), TTEntry{});
    }
}

TTEntry* TranspositionTable::probe(uint64_t key) {
    if (table_.empty()) return nullptr;
    TTEntry* e = &table_[key & mask_];
    return (e->flag != TT_EMPTY && e->key == key) ? e : nullptr;
}

void TranspositionTable::store(uint64_t key, int depth, int score, uint8_t flag,
                               Move bestMove, int ply) {
    if (table_.empty()) return;
    // Adjust mate scores so they are ply-independent.
    if (score > MATE_SCORE - 1000) score += ply;
    if (score < -(MATE_SCORE - 1000)) score -= ply;

    TTEntry* e = &table_[key & mask_];
    if (e->flag == TT_EMPTY || e->key != key || depth >= e->depth || e->age != age_) {
        e->key = key;
        e->depth = depth;
        e->score = score;
        e->flag = flag;
        e->bestMove = bestMove;
        e->age = static_cast<uint8_t>(age_);
    }
}

// ---------------------------------------------------------------------------
// Searcher
// ---------------------------------------------------------------------------

void Searcher::clear() {
    stopFlag_.store(false);
    tt.clear();
    for (int i = 0; i < MAX_PLY; ++i) {
        killers_[i][0] = Move{};
        killers_[i][1] = Move{};
        pvLength_[i] = 0;
    }
    for (int c = 0; c < 2; ++c)
        for (int f = 0; f < 64; ++f)
            for (int t = 0; t < 64; ++t) history_[c][f][t] = 0;
    nodes_ = 0;
    selDepth_ = 0;
}

bool Searcher::shouldStop() {
    if (stopFlag_.load()) return true;
    if (limits_.maxNodes != 0 && nodes_ >= limits_.maxNodes) return true;
    if (limits_.hardTimeMs >= 0) {
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - startTime_)
                                 .count();
        if (elapsed >= limits_.hardTimeMs) return true;
    }
    return false;
}

int Searcher::evaluateSideToMove() {
    const int score = evaluate(board);
    return board.side == WHITE ? score : -score;
}

void Searcher::orderMoves(Move* moves, int n, Move ttMove, int ply) {
    struct Scored {
        int score;
        Move move;
    };
    Scored scored[MAX_MOVES];
    for (int i = 0; i < n; ++i) {
        const Move m = moves[i];
        int s = 0;
        if (m == ttMove) {
            s = 10000000;
        } else if (m.isCapture()) {
            // MVV-LVA: most valuable victim, least valuable attacker.
            s = 1000000 + 10 * kPieceValue[m.captured()] - kPieceValue[m.piece()];
            if (m.isPromotion()) s += kPieceValue[m.promotion()];
        } else if (m.isPromotion()) {
            s = 900000 + kPieceValue[m.promotion()];
        } else if (m == killers_[ply][0]) {
            s = 800000;
        } else if (m == killers_[ply][1]) {
            s = 700000;
        } else {
            s = history_[board.side][m.from()][m.to()];
        }
        scored[i] = {s, m};
    }
    std::sort(scored, scored + n, [](const Scored& a, const Scored& b) {
        return a.score > b.score;
    });
    for (int i = 0; i < n; ++i) moves[i] = scored[i].move;
}

int Searcher::quiescence(int alpha, int beta, int ply) {
    if (ply >= MAX_PLY) return evaluateSideToMove();
    pvLength_[ply] = 0;
    if (ply >= MAX_PLY - 1) return evaluateSideToMove();
    ++nodes_;
    if (ply > selDepth_) selDepth_ = ply;
    if ((nodes_ & 2047) == 0 && shouldStop()) return 0;

    const bool inChk = board.inCheck(board.side);
    if (ply > 0) {
        if (board.repetitionCount() >= 3 || board.insufficientMaterial()) return 0;
        if (board.halfmove >= 100 && !inChk) return 0;
    }

    int standPat = -INF_SCORE;
    if (!inChk) {
        standPat = evaluateSideToMove();
        if (standPat >= beta) return beta;
        if (standPat > alpha) alpha = standPat;
    }

    Move moves[MAX_MOVES];
    const int n = board.generateMoves(moves, /*capturesOnly=*/!inChk);
    orderMoves(moves, n, Move{}, ply);

    int legalCount = 0;
    for (int i = 0; i < n; ++i) {
        board.makeMove(moves[i]);
        if (board.inCheck(opposite(board.side))) {
            board.unmakeMove();
            continue;
        }
        ++legalCount;
        const int score = -quiescence(-beta, -alpha, ply + 1);
        board.unmakeMove();
        if (shouldStop()) return alpha;
        if (score >= beta) return beta;
        if (score > alpha) alpha = score;
    }

    if (legalCount == 0) {
        if (inChk) return -MATE_SCORE + ply;  // no legal evasions
        // With no legal captures, distinguish an ordinary quiet position
        // from stalemate. Usually the first quiet move is legal, so this
        // check is cheap; a stalemate has no such move.
        Move allMoves[MAX_MOVES];
        const int total = board.generateMoves(allMoves);
        for (int i = 0; i < total; ++i) {
            board.makeMove(allMoves[i]);
            const bool legal = !board.inCheck(opposite(board.side));
            board.unmakeMove();
            if (legal) return alpha;
        }
        return 0;  // stalemate
    }
    if (board.halfmove >= 100) return 0;
    return alpha;
}

int Searcher::negamax(int depth, int alpha, int beta, int ply) {
    if (ply >= MAX_PLY) return evaluateSideToMove();
    pvLength_[ply] = 0;
    if (ply >= MAX_PLY - 1) return evaluateSideToMove();
    ++nodes_;
    if (ply > selDepth_) selDepth_ = ply;
    if ((nodes_ & 2047) == 0 && shouldStop()) return 0;

    // Draws: 50-move rule (mate takes precedence, so skip while in check
    // and let move generation decide), repetition, dead material.
    if (ply > 0) {
        if (board.halfmove >= 100 && !board.inCheck(board.side)) return 0;
        if (board.repetitionCount() >= 3) return 0;
        if (board.insufficientMaterial()) return 0;
    }

    if (depth <= 0) return quiescence(alpha, beta, ply);

    // Transposition table probe.
    Move ttMove;
    if (TTEntry* e = tt.probe(board.key)) {
        ttMove = e->bestMove;
        if (e->depth >= depth) {
            int score = e->score;
            if (score > MATE_SCORE - 1000) score -= ply;
            if (score < -(MATE_SCORE - 1000)) score += ply;
            if (e->flag == TT_EXACT) return score;
            if (e->flag == TT_LOWER && score >= beta) return score;
            if (e->flag == TT_UPPER && score <= alpha) return score;
        }
    }

    Move moves[MAX_MOVES];
    const int n = board.generateMoves(moves);
    orderMoves(moves, n, ttMove, ply);

    const int alphaOrig = alpha;
    Move bestMove;
    int bestScore = -INF_SCORE;
    int legalCount = 0;

    for (int i = 0; i < n; ++i) {
        if (ply == 0 && !limits_.rootFilter.empty() &&
            std::find(limits_.rootFilter.begin(), limits_.rootFilter.end(), moves[i]) ==
                limits_.rootFilter.end())
            continue;
        board.makeMove(moves[i]);
        if (board.inCheck(opposite(board.side))) {
            board.unmakeMove();
            continue;
        }
        ++legalCount;
        const int score = -negamax(depth - 1, -beta, -alpha, ply + 1);
        board.unmakeMove();
        if (shouldStop()) return 0;

        if (score > bestScore) {
            bestScore = score;
            bestMove = moves[i];
            if (score > alpha) {
                alpha = score;
                // Store a conventional PV: index zero is this node's move,
                // followed by the child's principal variation.
                pvTable_[ply][0] = moves[i];
                for (int j = 0; j < pvLength_[ply + 1]; ++j)
                    pvTable_[ply][j + 1] = pvTable_[ply + 1][j];
                pvLength_[ply] = pvLength_[ply + 1] + 1;
            }
        }
        if (alpha >= beta) {
            // Beta cutoff: update killer moves and history for quiet moves.
            if (!moves[i].isCapture() && !moves[i].isPromotion()) {
                if (killers_[ply][0] != moves[i]) {
                    killers_[ply][1] = killers_[ply][0];
                    killers_[ply][0] = moves[i];
                }
                history_[board.side][moves[i].from()][moves[i].to()] += depth * depth;
            }
            tt.store(board.key, depth, bestScore, TT_LOWER, bestMove, ply);
            return bestScore;
        }
    }

    if (legalCount == 0) {
        // Checkmate or stalemate.
        return board.inCheck(board.side) ? -MATE_SCORE + ply : 0;
    }
    if (board.halfmove >= 100) return 0;  // in-check case with legal moves

    const uint8_t flag = (bestScore <= alphaOrig) ? TT_UPPER : TT_EXACT;
    tt.store(board.key, depth, bestScore, flag, bestMove, ply);
    return bestScore;
}

SearchResult Searcher::search(const SearchLimits& limits) {
    return searchImpl(limits, true);
}

SearchResult Searcher::searchBackground(const SearchLimits& limits) {
    return searchImpl(limits, false);
}

SearchResult Searcher::searchImpl(const SearchLimits& limits, bool resetStop) {
    limits_ = limits;
    tt.newSearch();
    if (resetStop) stopFlag_.store(false);
    nodes_ = 0;
    selDepth_ = 0;
    for (int i = 0; i < MAX_PLY; ++i) pvLength_[i] = 0;
    startTime_ = std::chrono::steady_clock::now();

    SearchResult result;
    Move rootMoves[MAX_MOVES];
    int rootCount = board.generateLegalMoves(rootMoves);
    if (!limits_.rootFilter.empty()) {
        Move filteredMoves[MAX_MOVES];
        int filtered = 0;
        for (int i = 0; i < rootCount; ++i) {
            for (const Move f : limits_.rootFilter) {
                if (rootMoves[i] == f) {
                    filteredMoves[filtered++] = rootMoves[i];
                    break;
                }
            }
        }
        rootCount = filtered;
        for (int i = 0; i < rootCount; ++i) rootMoves[i] = filteredMoves[i];
    }
    if (rootCount == 0) {
        result.bestMove = Move{};
        result.score = board.inCheck(board.side) ? -MATE_SCORE : 0;
        return result;
    }

    Move bestMove = rootMoves[0];
    int bestScore = 0;
    int completedDepth = 0;
    std::vector<Move> bestPv;

    for (int depth = 1; depth <= limits_.maxDepth; ++depth) {
        // Soft time limit: do not start a new iteration.
        if (limits_.softTimeMs >= 0) {
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                     std::chrono::steady_clock::now() - startTime_)
                                     .count();
            if (elapsed >= limits_.softTimeMs) break;
        }

        const int score = negamax(depth, -INF_SCORE, INF_SCORE, 0);
        if (shouldStop()) break;  // discard the partial iteration

        bestScore = score;
        completedDepth = depth;
        if (pvLength_[0] > 0) bestMove = pvTable_[0][0];
        bestPv.clear();
        for (int i = 0; i < pvLength_[0]; ++i) bestPv.push_back(pvTable_[0][i]);

        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now() - startTime_)
                                   .count();
        const uint64_t nps = elapsedMs > 0 ? (nodes_ * 1000) / static_cast<uint64_t>(elapsedMs) : 0;

        std::ostringstream info;
        info << "info depth " << depth << " seldepth " << selDepth_ << " score ";
        if (bestScore > MATE_SCORE - 1000) {
            info << "mate " << (MATE_SCORE - bestScore + 1) / 2;
        } else if (bestScore < -(MATE_SCORE - 1000)) {
            info << "mate " << -(MATE_SCORE + bestScore + 1) / 2;
        } else {
            info << "cp " << bestScore;
        }
        info << " nodes " << nodes_ << " nps " << nps << " time " << elapsedMs << " pv";
        for (int i = 0; i < pvLength_[0]; ++i) info << ' ' << pvTable_[0][i].toString();
        writeOutputLine(info.str());

        if (limits_.infinite) continue;
        if (limits_.maxNodes != 0 && nodes_ >= limits_.maxNodes) break;
    }

    result.bestMove = bestMove;
    result.score = bestScore;
    result.depth = completedDepth;
    result.selDepth = selDepth_;
    result.nodes = nodes_;
    result.timeMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - startTime_)
                        .count();
    result.pv = bestPv;
    return result;
}

}  // namespace idk
