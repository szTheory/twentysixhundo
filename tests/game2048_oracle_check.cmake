cmake_minimum_required(VERSION 3.21)

get_filename_component(TWX_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(TWX_TEST_SOURCE "${TWX_ROOT}/tests/unit/test_game2048_oracle.c")
set(TWX_EXPECTATIONS "${TWX_ROOT}/tests/fixtures/game2048_play_expectations.h")
set(TWX_ORACLE_HEADER "${TWX_ROOT}/tests/fixtures/game2048_play_oracle.h")
foreach(TWX_INPUT IN ITEMS
    "${TWX_TEST_SOURCE}" "${TWX_EXPECTATIONS}" "${TWX_ORACLE_HEADER}")
  if(NOT EXISTS "${TWX_INPUT}" OR IS_DIRECTORY "${TWX_INPUT}")
    message(FATAL_ERROR "HARNESS_FAILURE: missing standalone oracle input ${TWX_INPUT}")
  endif()
endforeach()

find_program(TWX_C_COMPILER NAMES clang cc gcc)
if(NOT TWX_C_COMPILER)
  message(FATAL_ERROR "HARNESS_FAILURE: no C17 compiler (clang, cc, or gcc) is available")
endif()

string(RANDOM LENGTH 20 ALPHABET 0123456789abcdef TWX_RUN_ID)
set(TWX_BUILD_DIR "${TWX_ROOT}/build/game2048-oracle-${TWX_RUN_ID}")
if(EXISTS "${TWX_BUILD_DIR}" OR IS_SYMLINK "${TWX_BUILD_DIR}")
  message(FATAL_ERROR "HARNESS_FAILURE: standalone oracle build directory is not unique")
endif()
file(MAKE_DIRECTORY "${TWX_BUILD_DIR}")
# Compilers append the platform executable suffix (`.exe` on Windows), so the
# output path must carry it or the existence check below fails on that host.
if(CMAKE_HOST_WIN32)
  set(TWX_EXECUTABLE_SUFFIX ".exe")
else()
  set(TWX_EXECUTABLE_SUFFIX "")
endif()
set(TWX_EXECUTABLE "${TWX_BUILD_DIR}/game2048-oracle${TWX_EXECUTABLE_SUFFIX}")

execute_process(
  COMMAND "${TWX_C_COMPILER}" -std=c17 -Wall -Wextra -Werror -pedantic
    "-I${TWX_ROOT}/tests/fixtures"
    "${TWX_TEST_SOURCE}" -o "${TWX_EXECUTABLE}"
  TIMEOUT 30
  RESULT_VARIABLE TWX_COMPILE_RESULT
  OUTPUT_VARIABLE TWX_COMPILE_OUTPUT
  ERROR_VARIABLE TWX_COMPILE_ERROR
)
if(NOT "${TWX_COMPILE_RESULT}" STREQUAL "0")
  message(FATAL_ERROR "HARNESS_FAILURE: standalone C17 oracle compile failed\n${TWX_COMPILE_OUTPUT}\n${TWX_COMPILE_ERROR}")
endif()
if(NOT EXISTS "${TWX_EXECUTABLE}" OR IS_DIRECTORY "${TWX_EXECUTABLE}")
  message(FATAL_ERROR "HARNESS_FAILURE: compiler omitted the standalone oracle executable")
endif()

execute_process(
  COMMAND "${TWX_EXECUTABLE}"
  TIMEOUT 10
  RESULT_VARIABLE TWX_RUN_RESULT
  OUTPUT_VARIABLE TWX_RUN_OUTPUT
  ERROR_VARIABLE TWX_RUN_ERROR
)
if(NOT "${TWX_RUN_RESULT}" STREQUAL "0")
  message(FATAL_ERROR "ORACLE_MISMATCH: standalone positive oracle run failed\n${TWX_RUN_OUTPUT}\n${TWX_RUN_ERROR}")
endif()
if(NOT TWX_RUN_OUTPUT MATCHES "GAME2048_ORACLE_PASS")
  message(FATAL_ERROR "HARNESS_FAILURE: standalone oracle omitted GAME2048_ORACLE_PASS")
endif()

foreach(TWX_CONTROL_PAIR IN ITEMS
    "wrong-board|ORACLE_MISMATCH: wrong-board"
    "wrong-spawn|ORACLE_MISMATCH: wrong-spawn"
    "wrong-score|ORACLE_MISMATCH: wrong-score")
  string(REPLACE "|" ";" TWX_CONTROL_PARTS "${TWX_CONTROL_PAIR}")
  list(GET TWX_CONTROL_PARTS 0 TWX_CONTROL)
  list(GET TWX_CONTROL_PARTS 1 TWX_EXPECTED_DIAGNOSTIC)
  execute_process(
    COMMAND "${TWX_EXECUTABLE}" "--${TWX_CONTROL}"
    TIMEOUT 10
    RESULT_VARIABLE TWX_CONTROL_RESULT
    OUTPUT_VARIABLE TWX_CONTROL_OUTPUT
    ERROR_VARIABLE TWX_CONTROL_ERROR
  )
  set(TWX_CONTROL_COMBINED "${TWX_CONTROL_OUTPUT}\n${TWX_CONTROL_ERROR}")
  if("${TWX_CONTROL_RESULT}" MATCHES "[Tt]imeout")
    message(FATAL_ERROR
      "HARNESS_TIMEOUT: ${TWX_CONTROL} control exceeded its bounded runtime")
  elseif("${TWX_CONTROL_RESULT}${TWX_CONTROL_COMBINED}" MATCHES
      "Subprocess aborted|[Ss]ignal|[Ss]egmentation fault|[Aa]bort")
    message(FATAL_ERROR "HARNESS_CRASH: ${TWX_CONTROL} control crashed")
  elseif(NOT "${TWX_CONTROL_RESULT}" STREQUAL "1")
    message(FATAL_ERROR
      "HARNESS_NONZERO: ${TWX_CONTROL} control returned unexpected status ${TWX_CONTROL_RESULT}")
  endif()
  if(NOT TWX_CONTROL_COMBINED MATCHES "${TWX_EXPECTED_DIAGNOSTIC}")
    message(FATAL_ERROR "REPLAY_CONTROL_FAILURE: ${TWX_CONTROL} control had wrong diagnostic/timeout/crash\n${TWX_CONTROL_COMBINED}")
  endif()
endforeach()

message(STATUS "GAME2048_ORACLE_PASS: C17 source vectors, fixed replay checkpoints, and three intended negative controls verified")
