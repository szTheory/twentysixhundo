# Phase 51 CRLF text-consumer audit probe.
#
# This is a host probe, not the Windows end-to-end proof. It proves the two
# properties the Windows lane depends on once CMake's text-mode file(WRITE)
# has emitted CRLF:
#
#   1. file(READ) normalizes CRLF to LF, so every CMake-side consumer that
#      reads a generated text file through file(READ) never sees a carriage
#      return. The manifest parser in tests/titles/replay_manifest.c is the
#      only raw-byte consumer and is fixed separately.
#   2. An owner-token marker written with a CRLF ending is still stripped and
#      matched by twx_remove_owned_tree, and the SWEEP_EVIDENCE field regexes
#      capture their exact values from a CRLF-terminated receipt.
#
# The Darwin host cannot prove the Windows text-mode translation itself; the
# platform-gate / windows job is that proof.

function(twx_crlf_fail reason)
  message(FATAL_ERROR "CRLF_CONSUMERS_FAIL: ${reason}")
endfunction()

if(NOT DEFINED TWX_PROJECT_ROOT OR "${TWX_PROJECT_ROOT}" STREQUAL "")
  get_filename_component(TWX_PROJECT_ROOT "${CMAKE_CURRENT_LIST_DIR}/.."
    ABSOLUTE)
endif()
if(NOT DEFINED TWX_CRLF_WORK OR "${TWX_CRLF_WORK}" STREQUAL "")
  set(TWX_CRLF_WORK "${TWX_PROJECT_ROOT}/build/phase51-crlf-consumers")
endif()
file(MAKE_DIRECTORY "${TWX_CRLF_WORK}")
file(REAL_PATH "${TWX_CRLF_WORK}" TWX_CRLF_WORK_REAL)

include("${TWX_PROJECT_ROOT}/scripts/owned-tree.cmake")

# --- 1: file(READ) normalizes a CRLF line ending ---------------------------
set(TWX_CRLF_NORMALIZED "${TWX_CRLF_WORK_REAL}/normalization.txt")
file(WRITE "${TWX_CRLF_NORMALIZED}" "first\r\nsecond\r\n")
file(READ "${TWX_CRLF_NORMALIZED}" TWX_CRLF_NORMALIZED_TEXT)
string(FIND "${TWX_CRLF_NORMALIZED_TEXT}" "\r" TWX_CRLF_CR_POSITION)
if(NOT TWX_CRLF_CR_POSITION EQUAL -1)
  twx_crlf_fail("read-normalization")
endif()
if(NOT "${TWX_CRLF_NORMALIZED_TEXT}" STREQUAL "first\nsecond\n")
  twx_crlf_fail("read-normalization")
endif()

# --- 2: a CRLF owner marker is stripped and matched ------------------------
set(TWX_CRLF_OWNED "${TWX_CRLF_WORK_REAL}/owned")
file(MAKE_DIRECTORY "${TWX_CRLF_OWNED}")
set(TWX_CRLF_OWNER_TOKEN "crlf-owner-token-4a7c")
set(TWX_CRLF_OWNER_MARKER "${TWX_CRLF_OWNED}/.twx-check-owner")
file(WRITE "${TWX_CRLF_OWNER_MARKER}" "${TWX_CRLF_OWNER_TOKEN}\r\n")
twx_remove_owned_tree("${TWX_CRLF_OWNED}" "${TWX_CRLF_WORK_REAL}"
  "${TWX_CRLF_OWNER_MARKER}" "${TWX_CRLF_OWNER_TOKEN}")
if(EXISTS "${TWX_CRLF_OWNED}")
  twx_crlf_fail("owner-token")
endif()

# --- 3: receipt field regexes survive a CRLF ending ------------------------
set(TWX_CRLF_RECEIPT "${TWX_CRLF_WORK_REAL}/receipt.txt")
file(WRITE "${TWX_CRLF_RECEIPT}"
  "SWEEP_EVIDENCE: class=playable fault=call_cap expected=present expected_class=playable expected_fault=call_cap\r\n")
file(READ "${TWX_CRLF_RECEIPT}" TWX_CRLF_RECEIPT_TEXT)
# The same regexes twx_sweep_read_receipt applies to the single evidence line.
string(REGEX MATCH "SWEEP_EVIDENCE: [^\n]*" TWX_CRLF_EVIDENCE_LINE
  "${TWX_CRLF_RECEIPT_TEXT}")
string(REGEX MATCH " class=([^ \n]+)" TWX_CRLF_CLASS_MATCH
  "${TWX_CRLF_EVIDENCE_LINE}")
string(REGEX MATCH " fault=([^ \n]+)" TWX_CRLF_FAULT_MATCH
  "${TWX_CRLF_EVIDENCE_LINE}")
string(REGEX MATCH " expected=([a-z]+)" TWX_CRLF_EXPECTED_MATCH
  "${TWX_CRLF_EVIDENCE_LINE}")
string(REGEX MATCH " expected_class=([^ \n]+)" TWX_CRLF_EXPECTED_CLASS_MATCH
  "${TWX_CRLF_EVIDENCE_LINE}")
string(REGEX MATCH " expected_fault=([^ \n]+)" TWX_CRLF_EXPECTED_FAULT_MATCH
  "${TWX_CRLF_EVIDENCE_LINE}")
if(NOT TWX_CRLF_CLASS_MATCH OR NOT TWX_CRLF_FAULT_MATCH OR
   NOT TWX_CRLF_EXPECTED_MATCH OR NOT TWX_CRLF_EXPECTED_CLASS_MATCH OR
   NOT TWX_CRLF_EXPECTED_FAULT_MATCH)
  twx_crlf_fail("receipt-fields")
endif()
if(NOT "${TWX_CRLF_CLASS_MATCH}" STREQUAL " class=playable")
  twx_crlf_fail("receipt-fields")
endif()
if(NOT "${TWX_CRLF_FAULT_MATCH}" STREQUAL " fault=call_cap")
  twx_crlf_fail("receipt-fields")
endif()
if(NOT "${TWX_CRLF_EXPECTED_MATCH}" STREQUAL " expected=present")
  twx_crlf_fail("receipt-fields")
endif()
if(NOT "${TWX_CRLF_EXPECTED_CLASS_MATCH}" STREQUAL " expected_class=playable")
  twx_crlf_fail("receipt-fields")
endif()
if(NOT "${TWX_CRLF_EXPECTED_FAULT_MATCH}" STREQUAL " expected_fault=call_cap")
  twx_crlf_fail("receipt-fields")
endif()

message(STATUS "CRLF_CONSUMERS_PASS")
