cmake_minimum_required(VERSION 3.21)

# The Beacon title/start/complete rows are hand-derived from the ROM's own
# GRP0/GRP1 write schedule. Like tia_object_model_independence.cmake, this gate
# proves the derivation commit did not also change implementation sources, and
# that the model remains literal data rather than an emulator capture.

if(NOT DEFINED TWX_BEACON_LIVE_BASELINE OR
   NOT DEFINED TWX_BEACON_LIVE_COMMIT OR
   "${TWX_BEACON_LIVE_BASELINE}" STREQUAL "" OR
   "${TWX_BEACON_LIVE_COMMIT}" STREQUAL "")
  message(FATAL_ERROR
    "BEACON_LIVE_ROWS_INDEPENDENCE_FAIL: baseline and model commit are required")
endif()

# A gate over an empty range is not evidence of independence.
if("${TWX_BEACON_LIVE_BASELINE}" STREQUAL "${TWX_BEACON_LIVE_COMMIT}")
  message(FATAL_ERROR
    "BEACON_LIVE_ROWS_INDEPENDENCE_FAIL: baseline equals model commit")
endif()

execute_process(
  COMMAND git diff --name-only
    "${TWX_BEACON_LIVE_BASELINE}..${TWX_BEACON_LIVE_COMMIT}"
  WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/.."
  OUTPUT_VARIABLE TWX_BEACON_LIVE_CHANGED
  ERROR_VARIABLE TWX_BEACON_LIVE_GIT_ERROR
  RESULT_VARIABLE TWX_BEACON_LIVE_GIT_RESULT)

if(NOT TWX_BEACON_LIVE_GIT_RESULT EQUAL 0)
  message(FATAL_ERROR
    "BEACON_LIVE_ROWS_INDEPENDENCE_FAIL: git diff failed: ${TWX_BEACON_LIVE_GIT_ERROR}")
endif()

string(REPLACE "\r\n" "\n" TWX_BEACON_LIVE_CHANGED "${TWX_BEACON_LIVE_CHANGED}")
string(STRIP "${TWX_BEACON_LIVE_CHANGED}" TWX_BEACON_LIVE_CHANGED_STRIPPED)
if("${TWX_BEACON_LIVE_CHANGED_STRIPPED}" STREQUAL "")
  message(FATAL_ERROR
    "BEACON_LIVE_ROWS_INDEPENDENCE_FAIL: empty change set between baseline and model commit")
endif()

string(REPLACE "\n" ";" TWX_BEACON_LIVE_CHANGED_LIST "${TWX_BEACON_LIVE_CHANGED}")
foreach(TWX_BEACON_LIVE_PATH IN LISTS TWX_BEACON_LIVE_CHANGED_LIST)
  if(TWX_BEACON_LIVE_PATH MATCHES "^src/" OR
     TWX_BEACON_LIVE_PATH MATCHES "^include/")
    message(FATAL_ERROR
      "BEACON_LIVE_ROWS_INDEPENDENCE_FAIL: project path in derivation commit: ${TWX_BEACON_LIVE_PATH}")
  endif()
endforeach()

# A later header edit could still add a project include or a file read, so
# inspect the frozen route model itself.
set(TWX_BEACON_LIVE_MODEL
  "${CMAKE_CURRENT_LIST_DIR}/fixtures/beacon_relay/route_model.h")
file(READ "${TWX_BEACON_LIVE_MODEL}" TWX_BEACON_LIVE_MODEL_TEXT)
string(REPLACE "\r\n" "\n" TWX_BEACON_LIVE_MODEL_TEXT
  "${TWX_BEACON_LIVE_MODEL_TEXT}")
string(REPLACE "\n" ";" TWX_BEACON_LIVE_MODEL_LINES
  "${TWX_BEACON_LIVE_MODEL_TEXT}")
foreach(TWX_BEACON_LIVE_LINE IN LISTS TWX_BEACON_LIVE_MODEL_LINES)
  if(TWX_BEACON_LIVE_LINE MATCHES "^[ \t]*#include")
    if(TWX_BEACON_LIVE_LINE MATCHES "src/" OR
       TWX_BEACON_LIVE_LINE MATCHES "include/" OR
       TWX_BEACON_LIVE_LINE MATCHES "\\.\\.")
      message(FATAL_ERROR
        "BEACON_LIVE_ROWS_INDEPENDENCE_FAIL: project include in "
        "${TWX_BEACON_LIVE_MODEL}: ${TWX_BEACON_LIVE_LINE}")
    endif()
  endif()
endforeach()

# The three live screens must be literal 18-row by 160-column bitmaps in the
# header, not values loaded from a captured image at run time.
foreach(TWX_BEACON_LIVE_SCREEN IN ITEMS title start complete)
  set(TWX_BEACON_LIVE_MARKER
    "twx_beacon_live_${TWX_BEACON_LIVE_SCREEN}[18] = {")
  string(FIND "${TWX_BEACON_LIVE_MODEL_TEXT}" "${TWX_BEACON_LIVE_MARKER}"
    TWX_BEACON_LIVE_MARKER_POS)
  if(TWX_BEACON_LIVE_MARKER_POS EQUAL -1)
    message(FATAL_ERROR
      "BEACON_LIVE_ROWS_INDEPENDENCE_FAIL: missing live ${TWX_BEACON_LIVE_SCREEN} table")
  endif()
  string(SUBSTRING "${TWX_BEACON_LIVE_MODEL_TEXT}" ${TWX_BEACON_LIVE_MARKER_POS}
    -1 TWX_BEACON_LIVE_TAIL)
  string(FIND "${TWX_BEACON_LIVE_TAIL}" "};" TWX_BEACON_LIVE_END_POS)
  if(TWX_BEACON_LIVE_END_POS EQUAL -1)
    message(FATAL_ERROR
      "BEACON_LIVE_ROWS_INDEPENDENCE_FAIL: unterminated live ${TWX_BEACON_LIVE_SCREEN} table")
  endif()
  string(SUBSTRING "${TWX_BEACON_LIVE_TAIL}" 0 ${TWX_BEACON_LIVE_END_POS}
    TWX_BEACON_LIVE_BLOCK)
  string(REGEX MATCHALL "\"[01]+\"" TWX_BEACON_LIVE_ROWS
    "${TWX_BEACON_LIVE_BLOCK}")
  list(LENGTH TWX_BEACON_LIVE_ROWS TWX_BEACON_LIVE_ROW_COUNT)
  if(NOT TWX_BEACON_LIVE_ROW_COUNT EQUAL 18)
    message(FATAL_ERROR
      "BEACON_LIVE_ROWS_INDEPENDENCE_FAIL: live ${TWX_BEACON_LIVE_SCREEN} has "
      "${TWX_BEACON_LIVE_ROW_COUNT} rows, expected 18")
  endif()
  foreach(TWX_BEACON_LIVE_ROW IN LISTS TWX_BEACON_LIVE_ROWS)
    string(REGEX REPLACE "\"" "" TWX_BEACON_LIVE_BITS "${TWX_BEACON_LIVE_ROW}")
    string(LENGTH "${TWX_BEACON_LIVE_BITS}" TWX_BEACON_LIVE_BITS_LENGTH)
    if(NOT TWX_BEACON_LIVE_BITS_LENGTH EQUAL 160)
      message(FATAL_ERROR
        "BEACON_LIVE_ROWS_INDEPENDENCE_FAIL: live ${TWX_BEACON_LIVE_SCREEN} row "
        "has ${TWX_BEACON_LIVE_BITS_LENGTH} columns, expected 160")
    endif()
  endforeach()
endforeach()

message(STATUS "BEACON_LIVE_ROWS_INDEPENDENCE_PASS")
