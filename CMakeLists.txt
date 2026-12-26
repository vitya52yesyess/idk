cmake_minimum_required(VERSION 3.16)
project(idk VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Threads REQUIRED)

# Keep warning and optimization policy identical for the engine, CLI and tests.
function(idk_target_defaults target)
  target_compile_features(${target} PRIVATE cxx_std_20)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(${target} PRIVATE $<$<CONFIG:Release>:-O3>)
  elseif(MSVC)
    target_compile_options(${target} PRIVATE /W4)
  endif()
endfunction()

add_library(engine STATIC
  src/magic.cpp
  src/board.cpp
  src/eval.cpp
  src/search.cpp
  src/perft.cpp
  src/uci.cpp
)
target_include_directories(engine PUBLIC src)
target_link_libraries(engine PUBLIC Threads::Threads)
idk_target_defaults(engine)

add_executable(idk src/main.cpp)
target_link_libraries(idk PRIVATE engine)
idk_target_defaults(idk)

include(CTest)
if(BUILD_TESTING)
  add_executable(perft_test tests/perft_test.cpp)
  target_link_libraries(perft_test PRIVATE engine)
  idk_target_defaults(perft_test)
  add_test(NAME perft COMMAND perft_test)

  add_test(
    NAME uci_smoke
    COMMAND ${CMAKE_COMMAND}
            -DENGINE=$<TARGET_FILE:idk>
            -P ${CMAKE_SOURCE_DIR}/tests/uci_smoke.cmake
  )
  set_tests_properties(uci_smoke PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()
