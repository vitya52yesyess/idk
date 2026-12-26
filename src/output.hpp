// output.hpp — thread-safe line output shared by UCI and the search thread.
#pragma once

#include <iostream>
#include <mutex>
#include <string>

namespace idk {

inline std::mutex& outputMutex() {
    static std::mutex mutex;
    return mutex;
}

// Write a complete chunk while holding the same mutex as all other engine
// output. Flushing here keeps interactive UCI clients responsive.
inline void writeOutput(const std::string& text) {
    std::lock_guard<std::mutex> lock(outputMutex());
    std::cout << text;
    std::cout.flush();
}

inline void writeOutputLine(const std::string& line) { writeOutput(line + '\n'); }

}  // namespace idk
