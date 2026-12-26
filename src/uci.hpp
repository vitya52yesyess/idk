// uci.hpp — UCI (Universal Chess Interface) protocol handling.
#pragma once

#include <string>
#include <thread>
#include <vector>

#include "board.hpp"
#include "search.hpp"

namespace idk {

class UCI {
   public:
    UCI();
    void run();

   private:
    Board board_;
    Searcher searcher_;
    std::thread searchThread_;
    bool searching_ = false;
    bool quit_ = false;

    void handleCommand(const std::string& line);
    void handlePosition(const std::string& line);
    void handleGo(const std::string& line);
    void handleSetOption(const std::string& line);
    void stopSearch();
    void startSearch(const SearchLimits& limits, const std::vector<Move>& searchMoves);
};

}  // namespace idk
