// main.cpp — entry point: initialize attack tables and run the UCI loop.
#include <iostream>

#include "board.hpp"
#include "magic.hpp"
#include "uci.hpp"

int main() {
    idk::initAttackTables();
    idk::initMagic();
    idk::initZobrist();

    idk::UCI uci;
    uci.run();
    return 0;
}
