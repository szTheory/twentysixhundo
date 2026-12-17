cmake_minimum_required(VERSION 3.21)

# The documented TIA audio generator was transcribed from the Stella
# Programmer's Guide AUDC table and the 456-tick recurrence, not from this
# project's emulator. A published snapshot clone has no local development
# history, so this gate verifies pinned model digests and a recorded revision
# range instead of requiring the historical commits to exist. When the commits
# are present, it also runs the live `git diff` and compares it with the
# recorded change set.

include("${CMAKE_CURRENT_LIST_DIR}/independence_checks.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/fixtures/tia_audio_model.lock.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/fixtures/independence_evidence.lock.cmake")

set(TWX_MARKER "TIA_AUDIO_MODEL_INDEPENDENCE")
set(TWX_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
set(TWX_PROVENANCE_DOC "${TWX_ROOT}/tests/fixtures/PROVENANCE.md")

if(NOT DEFINED TWX_TIA_AUDIO_BASELINE OR
   NOT DEFINED TWX_TIA_AUDIO_MODEL_COMMIT OR
   "${TWX_TIA_AUDIO_BASELINE}" STREQUAL "" OR
   "${TWX_TIA_AUDIO_MODEL_COMMIT}" STREQUAL "")
  twx_independence_fail("${TWX_MARKER}" "baseline and model commit are required")
endif()

# The wiring and the recorded evidence must not drift apart.
if(NOT "${TWX_TIA_AUDIO_BASELINE}" STREQUAL
       "${TWX_INDEPENDENCE_TIA_AUDIO_BASELINE}" OR
   NOT "${TWX_TIA_AUDIO_MODEL_COMMIT}" STREQUAL
       "${TWX_INDEPENDENCE_TIA_AUDIO_MODEL_COMMIT}")
  twx_independence_fail("${TWX_MARKER}"
    "test wiring disagrees with the recorded independence evidence")
endif()

twx_independence_require_recorded_history(
  "${TWX_PROVENANCE_DOC}"
  "${TWX_INDEPENDENCE_TIA_AUDIO_BASELINE}"
  "${TWX_INDEPENDENCE_TIA_AUDIO_MODEL_COMMIT}"
  "${TWX_MARKER}")

# The digest pins are the fail-closed guard: replacing a model with
# implementation output changes the digest. The same digests must also be
# recorded in PROVENANCE.md.
foreach(TWX_PAIR IN ITEMS
    "tia_audio_model.h|${TWX_TIA_AUDIO_MODEL_SHA256}"
    "tia_audio_scenarios.h|${TWX_TIA_AUDIO_SCENARIOS_SHA256}"
    "tia_audio_anchors.h|${TWX_TIA_AUDIO_ANCHORS_SHA256}")
  string(REPLACE "|" ";" TWX_FIELDS "${TWX_PAIR}")
  list(GET TWX_FIELDS 0 TWX_NAME)
  list(GET TWX_FIELDS 1 TWX_EXPECTED)
  twx_independence_check_digest(
    "${CMAKE_CURRENT_LIST_DIR}/fixtures/${TWX_NAME}"
    "${TWX_EXPECTED}" "${TWX_NAME}" "${TWX_MARKER}")
  twx_independence_require_doc_text(
    "${TWX_PROVENANCE_DOC}" "${TWX_EXPECTED}"
    "${TWX_MARKER}" "pinned ${TWX_NAME} digest")
  twx_independence_check_not_implementation(
    "${TWX_EXPECTED}" "${TWX_ROOT}" "${TWX_MARKER}" "${TWX_NAME}")
endforeach()

# The digest pins alone cannot prove a later header edit did not add a project
# include, so inspect the frozen headers themselves. Only the #include
# directives are checked; prose may mention src/tia.c.
set(TWX_TIA_AUDIO_HEADERS
  "${CMAKE_CURRENT_LIST_DIR}/fixtures/tia_audio_model.h"
  "${CMAKE_CURRENT_LIST_DIR}/fixtures/tia_audio_scenarios.h"
  "${CMAKE_CURRENT_LIST_DIR}/fixtures/tia_audio_anchors.h")
foreach(TWX_TIA_AUDIO_HEADER IN LISTS TWX_TIA_AUDIO_HEADERS)
  file(READ "${TWX_TIA_AUDIO_HEADER}" TWX_TIA_AUDIO_HEADER_TEXT)
  string(REPLACE "\r\n" "\n" TWX_TIA_AUDIO_HEADER_TEXT
    "${TWX_TIA_AUDIO_HEADER_TEXT}")
  string(REPLACE "\n" ";" TWX_TIA_AUDIO_HEADER_LINES
    "${TWX_TIA_AUDIO_HEADER_TEXT}")
  foreach(TWX_TIA_AUDIO_LINE IN LISTS TWX_TIA_AUDIO_HEADER_LINES)
    if(TWX_TIA_AUDIO_LINE MATCHES "^[ \t]*#include")
      if(TWX_TIA_AUDIO_LINE MATCHES "src/" OR
         TWX_TIA_AUDIO_LINE MATCHES "include/" OR
         TWX_TIA_AUDIO_LINE MATCHES "\\.\\.")
        message(FATAL_ERROR
          "TIA_AUDIO_MODEL_INDEPENDENCE_FAIL: project include in "
          "${TWX_TIA_AUDIO_HEADER}: ${TWX_TIA_AUDIO_LINE}")
      endif()
    endif()
  endforeach()
endforeach()

twx_independence_check_live_history(
  "${TWX_ROOT}"
  "${TWX_INDEPENDENCE_TIA_AUDIO_BASELINE}"
  "${TWX_INDEPENDENCE_TIA_AUDIO_MODEL_COMMIT}"
  "${TWX_INDEPENDENCE_TIA_AUDIO_CHANGED_PATHS}"
  "${TWX_MARKER}")

message(STATUS "TIA_AUDIO_MODEL_INDEPENDENCE_PASS")
