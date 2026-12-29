# uci_smoke.cmake — drives the engine through a short UCI session and
# verifies the expected responses. Usage: cmake -DENGINE=<path> -P uci_smoke.cmake
if(NOT DEFINED ENGINE)
  message(FATAL_ERROR "ENGINE not set")
endif()

set(INPUT_FILE "${CMAKE_CURRENT_BINARY_DIR}/uci_input.txt")
set(OUTPUT_FILE "${CMAKE_CURRENT_BINARY_DIR}/uci_output.txt")

file(WRITE "${INPUT_FILE}"
"uci
isready
position startpos moves e2e4 e7e5 g1f3
go depth 3
bench 4
")

execute_process(
  COMMAND "${ENGINE}"
  INPUT_FILE "${INPUT_FILE}"
  OUTPUT_FILE "${OUTPUT_FILE}"
  OUTPUT_VARIABLE OUT
  ERROR_VARIABLE ERR
  TIMEOUT 60
)

file(READ "${OUTPUT_FILE}" OUT)

# "go" is asynchronous: stdin reaches EOF right after it, so the search may be
# cut short and the move it reports is not deterministic. "bench" is handled
# on the main thread and first joins any running search, which makes both its
# own output and the preceding "bestmove" line deterministic.
foreach(EXPECTED "uciok" "readyok" "bestmove" "info depth 4" "bench depth 4")
  string(FIND "${OUT}" "${EXPECTED}" POS)
  if(POS EQUAL -1)
    message(FATAL_ERROR "UCI smoke test failed: missing '${EXPECTED}' in output:\n${OUT}")
  endif()
endforeach()

message(STATUS "UCI smoke test passed")
