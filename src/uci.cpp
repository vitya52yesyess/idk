// uci.cpp — UCI protocol implementation.
//
// Supported commands: uci, isready, ucinewgame, setoption, position,
// go, stop, quit, plus the debugging helpers perft, bench, d, fen, eval
// and moves. Search runs on a background thread so that `stop`, `isready`
// and `quit` stay responsive while the engine is thinking.
#include "uci.hpp"

#include <algorithm>
#include <iostream>
#include <limits>
#include <sstream>
#include <utility>

#include "eval.hpp"
#include "output.hpp"
#include "perft.hpp"

namespace idk {
namespace {

std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> tokens;
    std::istringstream in(s);
    std::string tok;
    while (in >> tok) tokens.push_back(tok);
    return tokens;
}

bool isGoKeyword(const std::string& token) {
    static const char* keywords[] = {"searchmoves", "depth", "movetime", "wtime", "btime",
                                     "winc", "binc", "movestogo", "nodes", "mate",
                                     "infinite", "ponder"};
    for (const char* keyword : keywords)
        if (token == keyword) return true;
    return false;
}

}  // namespace

UCI::UCI() {
    board_.setStartPos();
    searcher_.setHashSize(64);  // default 64 MB transposition table
}

void UCI::stopSearch() {
    if (searchThread_.joinable()) {
        searcher_.requestStop();
        searchThread_.join();
        searching_ = false;
    }
}

void UCI::startSearch(const SearchLimits& limits, const std::vector<Move>& searchMoves) {
    stopSearch();
    SearchLimits adjusted = limits;
    adjusted.rootFilter = searchMoves;
    searcher_.board = board_;
    // Reset only the per-search state. Keeping the transposition table lets
    // entries found while thinking about the previous move be reused, which
    // is worth a noticeable amount of depth in blitz time controls.
    searcher_.prepareSearch();
    searching_ = true;
    searchThread_ = std::thread([this, adjusted]() {
        const SearchResult result = searcher_.searchBackground(adjusted);
        writeOutputLine("bestmove " + result.bestMove.toString());
    });
}

void UCI::handlePosition(const std::string& line) {
    stopSearch();
    const std::vector<std::string> tokens = split(line);
    // tokens[0] == "position"
    Board next;
    size_t i = 1;
    if (i < tokens.size() && tokens[i] == "startpos") {
        next.setStartPos();
        ++i;
    } else if (i < tokens.size() && tokens[i] == "fen") {
        std::string fen;
        for (size_t j = i + 1; j < tokens.size() && tokens[j] != "moves"; ++j) {
            if (!fen.empty()) fen += ' ';
            fen += tokens[j];
        }
        if (!next.setFEN(fen)) {
            std::cerr << "Invalid FEN: " << fen << std::endl;
            return;
        }
        i = 1;
        while (i < tokens.size() && tokens[i] != "moves") ++i;
    } else {
        return;
    }
    if (i < tokens.size() && tokens[i] == "moves") {
        for (size_t j = i + 1; j < tokens.size(); ++j) {
            Move m;
            if (!next.parseMove(tokens[j], m)) {
                std::cerr << "Illegal move in position command: " << tokens[j] << std::endl;
                return;
            }
            next.makeMove(m);
        }
    }
    // Commit only after the complete position command has been validated.
    board_ = std::move(next);
}

void UCI::handleGo(const std::string& line) {
    const std::vector<std::string> tokens = split(line);
    SearchLimits limits;
    int64_t wtime = -1, btime = -1, winc = 0, binc = 0, movetime = -1;
    int movestogo = 20;
    std::vector<Move> searchMoves;

    for (size_t i = 1; i < tokens.size(); ++i) {
        const std::string& t = tokens[i];
        auto nextInt = [&](int64_t& out) {
            if (i + 1 < tokens.size()) out = std::stoll(tokens[++i]);
        };
        if (t == "depth") {
            int64_t d = 64;
            nextInt(d);
            limits.maxDepth = static_cast<int>(d);
        } else if (t == "movetime") {
            nextInt(movetime);
        } else if (t == "wtime") {
            nextInt(wtime);
        } else if (t == "btime") {
            nextInt(btime);
        } else if (t == "winc") {
            nextInt(winc);
        } else if (t == "binc") {
            nextInt(binc);
        } else if (t == "movestogo") {
            int64_t m = 20;
            nextInt(m);
            movestogo = static_cast<int>(m);
        } else if (t == "nodes") {
            int64_t nd = 0;
            nextInt(nd);
            limits.maxNodes = nd > 0 ? static_cast<uint64_t>(nd) : 0;
        } else if (t == "infinite" || t == "ponder") {
            limits.infinite = true;
        } else if (t == "mate") {
            int64_t ignored = 0;
            nextInt(ignored);
        } else if (t == "searchmoves") {
            // A searchmoves list ends at the next go parameter, not at the
            // end of the command line.
            while (i + 1 < tokens.size() && !isGoKeyword(tokens[i + 1])) {
                Move m;
                if (board_.parseMove(tokens[i + 1], m)) searchMoves.push_back(m);
                ++i;
            }
        }
    }

    if (movestogo < 1) movestogo = 1;
    if (limits.infinite) limits.maxDepth = std::numeric_limits<int>::max();

    if (limits.infinite) {
        limits.softTimeMs = -1;
        limits.hardTimeMs = -1;
    } else if (movetime >= 0) {
        limits.softTimeMs = movetime;
        limits.hardTimeMs = movetime;
    } else if (wtime >= 0 || btime >= 0) {
        const int64_t remaining = (board_.side == WHITE) ? wtime : btime;
        const int64_t inc = (board_.side == WHITE) ? winc : binc;
        if (remaining > 0) {
            const int64_t base = remaining / movestogo + inc * 3 / 4;
            int64_t hard = base * 3;
            hard = std::min(hard, remaining - 50);
            if (hard < 1) hard = 1;
            limits.softTimeMs = base;
            limits.hardTimeMs = hard;
        } else {
            limits.softTimeMs = 1;
            limits.hardTimeMs = 1;
        }
    }
    startSearch(limits, searchMoves);
}

void UCI::handleSetOption(const std::string& line) {
    stopSearch();
    const std::vector<std::string> tokens = split(line);
    std::string name;
    std::string value;
    bool hasValue = false;
    for (size_t i = 1; i < tokens.size(); ++i) {
        if (tokens[i] == "name") {
            for (size_t j = i + 1; j < tokens.size() && tokens[j] != "value"; ++j) {
                if (!name.empty()) name += ' ';
                name += tokens[j];
            }
        } else if (tokens[i] == "value") {
            for (size_t j = i + 1; j < tokens.size(); ++j) {
                if (!value.empty()) value += ' ';
                value += tokens[j];
            }
            hasValue = true;
        }
    }
    if (name == "Hash" && hasValue) {
        try {
            const unsigned long hash = std::stoul(value);
            if (hash >= 1 && hash <= 1024) searcher_.setHashSize(static_cast<size_t>(hash));
        } catch (...) {
            // Ignore malformed option values rather than terminating UCI.
        }
    } else if (name == "Clear Hash") {
        searcher_.clear();
    }
    // Other options (e.g. Threads) are accepted and ignored: the engine
    // is single-threaded.
}

void UCI::handleCommand(const std::string& line) {
    if (line.empty()) return;
    const std::vector<std::string> tokens = split(line);
    const std::string& cmd = tokens[0];

    if (cmd == "uci") {
        writeOutputLine("id name Idk 1.0");
        writeOutputLine("id author vitya52yesyess");
        writeOutputLine("option name Hash type spin default 64 min 1 max 1024");
        writeOutputLine("option name Threads type spin default 1 min 1 max 1");
        writeOutputLine("uciok");
    } else if (cmd == "isready") {
        writeOutputLine("readyok");
    } else if (cmd == "ucinewgame") {
        stopSearch();
        searcher_.clear();
    } else if (cmd == "setoption") {
        handleSetOption(line);
    } else if (cmd == "position") {
        handlePosition(line);
    } else if (cmd == "go") {
        handleGo(line);
    } else if (cmd == "stop") {
        stopSearch();
    } else if (cmd == "quit") {
        stopSearch();
        quit_ = true;
    } else if (cmd == "perft") {
        stopSearch();
        const int depth = tokens.size() > 1 ? std::stoi(tokens[1]) : 3;
        perftDivide(board_, depth);
    } else if (cmd == "bench") {
        stopSearch();
        const int depth = tokens.size() > 1 ? std::stoi(tokens[1]) : 10;
        Board benchBoard;
        benchBoard.setStartPos();
        searcher_.board = benchBoard;
        searcher_.clear();
        SearchLimits limits;
        limits.maxDepth = depth;
        const SearchResult r = searcher_.search(limits);
        const uint64_t nps = r.timeMs > 0 ? (r.nodes * 1000) / static_cast<uint64_t>(r.timeMs) : 0;
        std::ostringstream out;
        out << "bench depth " << depth << ": " << r.nodes << " nodes, " << nps
            << " nps, bestmove " << r.bestMove.toString();
        writeOutputLine(out.str());
    } else if (cmd == "d") {
        stopSearch();
        writeOutput(board_.toString());
    } else if (cmd == "fen") {
        stopSearch();
        writeOutputLine(board_.toFEN());
    } else if (cmd == "eval") {
        stopSearch();
        const int score = evaluate(board_);
        writeOutputLine("eval: " + std::to_string(score) + " (from White's perspective)");
    } else if (cmd == "moves") {
        stopSearch();
        Move moves[MAX_MOVES];
        const int n = board_.generateLegalMoves(moves);
        std::ostringstream out;
        for (int i = 0; i < n; ++i) out << moves[i].toString() << ' ';
        writeOutputLine(out.str());
    }
    // Unknown commands are ignored, as required by the UCI spec.
}

void UCI::run() {
    std::string line;
    while (!quit_ && std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        handleCommand(line);
    }
    stopSearch();
}

}  // namespace idk
