cmake_minimum_required(VERSION 3.21)

# The Beacon title/start/complete rows are hand-derived from the ROM's own
# GRP0/GRP1 write schedule. A published snapshot clone has no local development
# history, so this gate verifies the pinned route-model digest and a recorded
# revision range instead of requiring the historical commits to exist. When the
# commits are present, it also runs the live `git diff` and compares it with the
# recorded change set. The model must remain literal data rather than an
# emulator capture.

include("${CMAKE_CURRENT_LIST_DIR}/independence_checks.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/fixtures/beacon_relay/admission.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/fixtures/independence_evidence.lock.cmake")

set(TWX_MARKER "BEACON_LIVE_ROWS_INDEPENDENCE")
set(TWX_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
set(TWX_PROVENANCE_DOC "${TWX_ROOT}/tests/fixtures/PROVENANCE.md")
set(TWX_BEACON_LIVE_MODEL
  "${CMAKE_CURRENT_LIST_DIR}/fixtures/beacon_relay/route_model.h")

if(NOT DEFINED TWX_BEACON_LIVE_BASELINE OR
   NOT DEFINED TWX_BEACON_LIVE_COMMIT OR
   "${TWX_BEACON_LIVE_BASELINE}" STREQUAL "" OR
   "${TWX_BEACON_LIVE_COMMIT}" STREQUAL "")
  twx_independence_fail("${TWX_MARKER}" "baseline and model commit are required")
endif()

# The wiring and the recorded evidence must not drift apart.
if(NOT "${TWX_BEACON_LIVE_BASELINE}" STREQUAL
       "${TWX_INDEPENDENCE_BEACON_LIVE_BASELINE}" OR
   NOT "${TWX_BEACON_LIVE_COMMIT}" STREQUAL
       "${TWX_INDEPENDENCE_BEACON_LIVE_MODEL_COMMIT}")
  twx_independence_fail("${TWX_MARKER}"
    "test wiring disagrees with the recorded independence evidence")
endif()

twx_independence_require_recorded_history(
  "${TWX_PROVENANCE_DOC}"
  "${TWX_INDEPENDENCE_BEACON_LIVE_BASELINE}"
  "${TWX_INDEPENDENCE_BEACON_LIVE_MODEL_COMMIT}"
  "${TWX_MARKER}")

# The admission manifest is the pinned model identity. The same digest must also
# be recorded in PROVENANCE.md, and the model must not be a byte copy of an
# implementation source.
twx_independence_check_digest(
  "${TWX_BEACON_LIVE_MODEL}"
  "${TWX_BEACON_ADMISSION_INPUT_MODEL_SHA256}"
  "beacon route_model.h" "${TWX_MARKER}")
twx_independence_require_doc_text(
  "${TWX_PROVENANCE_DOC}" "${TWX_BEACON_ADMISSION_INPUT_MODEL_SHA256}"
  "${TWX_MARKER}" "pinned beacon route_model.h digest")
twx_independence_check_not_implementation(
  "${TWX_BEACON_ADMISSION_INPUT_MODEL_SHA256}" "${TWX_ROOT}"
  "${TWX_MARKER}" "beacon route_model.h")

# A later header edit could still add a project include or a file read, so
# inspect the frozen route model itself.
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
  set(TWX_BEACON_LIVE_TABLE_MARKER
    "twx_beacon_live_${TWX_BEACON_LIVE_SCREEN}[18] = {")
  string(FIND "${TWX_BEACON_LIVE_MODEL_TEXT}" "${TWX_BEACON_LIVE_TABLE_MARKER}"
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

twx_independence_check_live_history(
  "${TWX_ROOT}"
  "${TWX_INDEPENDENCE_BEACON_LIVE_BASELINE}"
  "${TWX_INDEPENDENCE_BEACON_LIVE_MODEL_COMMIT}"
  "${TWX_INDEPENDENCE_BEACON_LIVE_CHANGED_PATHS}"
  "${TWX_MARKER}")

message(STATUS "BEACON_LIVE_ROWS_INDEPENDENCE_PASS")
