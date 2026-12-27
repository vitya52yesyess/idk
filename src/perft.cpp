// perft.cpp — see perft.hpp.
#include "perft.hpp"

#include <string>

#include "output.hpp"

namespace idk {

uint64_t perft(Board& board, int depth) {
    if (depth <= 0) return 1;
    Move moves[MAX_MOVES];
    const int n = board.generateMoves(moves);
    uint64_t nodes = 0;
    for (int i = 0; i < n; ++i) {
        board.makeMove(moves[i]);
        if (!board.inCheck(opposite(board.side))) nodes += perft(board, depth - 1);
        board.unmakeMove();
    }
    return nodes;
}

uint64_t perftDivide(Board& board, int depth) {
    if (depth <= 0) {
        writeOutputLine("Nodes searched: 1");
        return 1;
    }
    Move moves[MAX_MOVES];
    const int n = board.generateMoves(moves);
    uint64_t total = 0;
    for (int i = 0; i < n; ++i) {
        board.makeMove(moves[i]);
        if (!board.inCheck(opposite(board.side))) {
            const uint64_t nodes = perft(board, depth - 1);
            writeOutputLine(moves[i].toString() + ": " + std::to_string(nodes));
            total += nodes;
        }
        board.unmakeMove();
    }
    writeOutputLine("Nodes searched: " + std::to_string(total));
    return total;
}

}  // namespace idk
